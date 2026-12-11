#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include "http_server.h"
#include "../core/common.h"

#include <algorithm>
#include <cctype>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

namespace ff {

namespace {

constexpr size_t kMaxHeaderBytes = 8192;
constexpr size_t kMaxBodyBytes = 4096;
constexpr int64_t kConnTimeoutMs = 10000;

struct ConnState {
    SOCKET sock = INVALID_SOCKET;
    std::string inBuf;
    std::string outBuf;
    size_t outSent = 0;
    int64_t createdMs = 0;
    int64_t lastActivityMs = 0;
    bool headerParsed = false;
    size_t headerEnd = 0;
    size_t contentLength = 0;
    bool hasContentLength = false;
    std::string method;
    std::string path;
    std::string host;
    std::string origin;
    std::string auth;
    std::string contentType;
    bool closingAfterSend = false;
    int64_t closeDeadlineMs = 0;
};

const char* statusText(int code) {
    switch (code) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 408: return "Request Timeout";
        case 413: return "Payload Too Large";
        case 415: return "Unsupported Media Type";
        case 500: return "Internal Server Error";
        default: return "Error";
    }
}

std::string buildHttpReply(int code, const std::string& jsonBody) {
    std::string out;
    out.reserve(jsonBody.size() + 256);
    out += "HTTP/1.1 " + std::to_string(code) + " " + statusText(code) + "\r\n";
    out += "Content-Type: application/json; charset=utf-8\r\n";
    out += "Content-Length: " + std::to_string(jsonBody.size()) + "\r\n";
    out += "Cache-Control: no-store\r\n";
    out += "X-Content-Type-Options: nosniff\r\n";
    out += "Connection: close\r\n\r\n";
    out += jsonBody;
    return out;
}

std::string trimAscii(const std::string& s) {
    size_t b = 0;
    while (b < s.size() && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
    size_t e = s.size();
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
    return s.substr(b, e - b);
}

bool isAllowedLoopbackHost(const std::string& host, uint16_t expectedPort) {
    std::string h = ToLowerAscii(trimAscii(host));
    if (h.empty()) return false;
    std::string pStr = std::to_string(expectedPort);
    return h == ("127.0.0.1:" + pStr) || h == ("localhost:" + pStr) ||
           h == "127.0.0.1" || h == "localhost";
}

bool isAllowedOrigin(const std::string& origin) {
    return trimAscii(origin).empty();
}

bool isBearerMatch(const std::string& authHeader, const std::string& expectedToken) {
    std::string a = trimAscii(authHeader);
    if (a.size() < 7) return false;
    std::string prefix = ToLowerAscii(a.substr(0, 7));
    if (prefix != "bearer ") return false;
    std::string got = trimAscii(a.substr(7));
    return TimingSafeEqual(got, expectedToken);
}

void createWakePair(SOCKET& sendSock, SOCKET& recvSock) {
    sendSock = INVALID_SOCKET;
    recvSock = INVALID_SOCKET;
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    SOCKET r = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET || r == INVALID_SOCKET) {
        if (s != INVALID_SOCKET) closesocket(s);
        if (r != INVALID_SOCKET) closesocket(r);
        return;
    }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (bind(r, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
        int len = sizeof(addr);
        if (getsockname(r, reinterpret_cast<sockaddr*>(&addr), &len) == 0) {
            if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
                u_long nb = 1;
                ioctlsocket(r, FIONBIO, &nb);
                ioctlsocket(s, FIONBIO, &nb);
                sendSock = s;
                recvSock = r;
                return;
            }
        }
    }
    closesocket(s);
    closesocket(r);
}

void finishConnWithJson(ConnState& c, int code, const std::string& jsonStr) {
    c.outBuf = buildHttpReply(code, jsonStr);
    c.outSent = 0;
}

void processParsedRequest(ConnState& c, uint16_t port, const std::string& token, const HttpRouteHandler& handler) {
    if (!isAllowedLoopbackHost(c.host, port) || !isAllowedOrigin(c.origin)) {
        finishConnWithJson(c, 403, R"({"ok":false,"error":"forbidden"})");
        return;
    }

    if (c.method == "GET" && c.path == "/health") {
        HttpResponse resp = handler(c.method, c.path, nullptr);
        finishConnWithJson(c, resp.status, resp.bodyJson);
        return;
    }

    if (!isBearerMatch(c.auth, token)) {
        finishConnWithJson(c, 401, R"({"ok":false,"error":"unauthorized"})");
        return;
    }

    if (c.method == "POST") {
        std::string ct = ToLowerAscii(trimAscii(c.contentType));
        if (ct.rfind("application/json", 0) != 0) {
            finishConnWithJson(c, 415, R"({"ok":false,"error":"unsupported media type"})");
            return;
        }
        std::string bodyStr = c.inBuf.substr(c.headerEnd, c.contentLength);
        Json parsed;
        if (bodyStr.empty()) {
            parsed = Json::object();
        } else if (!JsonParser::parse(bodyStr, parsed) || !parsed.isObject()) {
            finishConnWithJson(c, 400, R"({"ok":false,"error":"invalid json"})");
            return;
        }
        HttpResponse resp = handler(c.method, c.path, &parsed);
        finishConnWithJson(c, resp.status, resp.bodyJson);
        return;
    }

    if (c.method == "GET") {
        HttpResponse resp = handler(c.method, c.path, nullptr);
        finishConnWithJson(c, resp.status, resp.bodyJson);
        return;
    }

    finishConnWithJson(c, 405, R"({"ok":false,"error":"method not allowed"})");
}

bool parseHeaders(ConnState& c, int& errorCodeOut, std::string& errorJsonOut) {
    size_t pos = c.inBuf.find("\r\n\r\n");
    if (pos == std::string::npos) {
        if (c.inBuf.size() > kMaxHeaderBytes) {
            errorCodeOut = 413;
            errorJsonOut = R"({"ok":false,"error":"header too large"})";
            return true;
        }
        return false;
    }
    c.headerEnd = pos + 4;
    c.headerParsed = true;

    std::string hdr = c.inBuf.substr(0, pos);
    size_t lineEnd = hdr.find("\r\n");
    std::string reqLine = (lineEnd == std::string::npos) ? hdr : hdr.substr(0, lineEnd);

    size_t sp1 = reqLine.find(' ');
    size_t sp2 = (sp1 == std::string::npos) ? std::string::npos : reqLine.find(' ', sp1 + 1);
    if (sp1 == std::string::npos || sp2 == std::string::npos) {
        errorCodeOut = 400;
        errorJsonOut = R"({"ok":false,"error":"malformed request line"})";
        return true;
    }
    c.method = reqLine.substr(0, sp1);
    std::string rawTarget = reqLine.substr(sp1 + 1, sp2 - sp1 - 1);
    size_t qPos = rawTarget.find('?');
    c.path = (qPos == std::string::npos) ? rawTarget : rawTarget.substr(0, qPos);

    size_t cur = (lineEnd == std::string::npos) ? hdr.size() : lineEnd + 2;
    while (cur < hdr.size()) {
        size_t next = hdr.find("\r\n", cur);
        std::string line = (next == std::string::npos) ? hdr.substr(cur) : hdr.substr(cur, next - cur);
        size_t col = line.find(':');
        if (col != std::string::npos) {
            std::string k = ToLowerAscii(trimAscii(line.substr(0, col)));
            std::string v = trimAscii(line.substr(col + 1));
            if (k == "host") c.host = v;
            else if (k == "origin") c.origin = v;
            else if (k == "authorization") c.auth = v;
            else if (k == "content-type") c.contentType = v;
            else if (k == "content-length") {
                if (v.empty() || v.size() > 12) {
                    errorCodeOut = 400;
                    errorJsonOut = R"({"ok":false,"error":"invalid content-length"})";
                    return true;
                }
                bool allDigits = true;
                for (char ch : v) {
                    if (ch < '0' || ch > '9') { allDigits = false; break; }
                }
                if (!allDigits) {
                    errorCodeOut = 400;
                    errorJsonOut = R"({"ok":false,"error":"invalid content-length"})";
                    return true;
                }
                c.contentLength = static_cast<size_t>(strtoull(v.c_str(), nullptr, 10));
                c.hasContentLength = true;
            }
        }
        if (next == std::string::npos) break;
        cur = next + 2;
    }

    if (c.contentLength > kMaxBodyBytes) {
        errorCodeOut = 413;
        errorJsonOut = R"({"ok":false,"error":"payload too large"})";
        return true;
    }
    return true;
}

}  // namespace

LocalHttpServer::~LocalHttpServer() {
    stop();
}

bool LocalHttpServer::start(uint16_t port, const std::string& token, HttpRouteHandler handler, std::string& errOut) {
    stop();
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        errOut = "WSAStartup failed";
        return false;
    }
    wsaStarted_ = true;

    SOCKET ls = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (ls == INVALID_SOCKET) {
        errOut = "socket() failed";
        WSACleanup();
        wsaStarted_ = false;
        return false;
    }
    BOOL yes = 1;
    setsockopt(ls, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&yes), sizeof(yes));
    u_long nb = 1;
    ioctlsocket(ls, FIONBIO, &nb);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);
    if (bind(ls, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        errOut = "bind(127.0.0.1:" + std::to_string(port) + ") failed: WSA " + std::to_string(WSAGetLastError());
        closesocket(ls);
        return false;
    }
    int alen = sizeof(addr);
    if (getsockname(ls, reinterpret_cast<sockaddr*>(&addr), &alen) == 0) {
        port_ = ntohs(addr.sin_port);
    } else {
        port_ = port;
    }
    if (listen(ls, 16) != 0) {
        errOut = "listen() failed";
        closesocket(ls);
        return false;
    }

    SOCKET ws = INVALID_SOCKET, wr = INVALID_SOCKET;
    createWakePair(ws, wr);

    listenSock_ = static_cast<uintptr_t>(ls);
    wakeSendSock_ = static_cast<uintptr_t>(ws);
    wakeRecvSock_ = static_cast<uintptr_t>(wr);
    token_ = token;
    handler_ = std::move(handler);
    stopRequested_.store(false);
    running_.store(true);

    thread_ = std::thread([this]() { serverLoop(); });
    return true;
}

void LocalHttpServer::wakeLoop() {
    SOCKET s = static_cast<SOCKET>(wakeSendSock_);
    if (s != INVALID_SOCKET) {
        char b = 1;
        send(s, &b, 1, 0);
    }
}

void LocalHttpServer::stop() {
    if (!running_.load() && listenSock_ == ~uintptr_t(0)) return;
    stopRequested_.store(true);
    wakeLoop();
    if (thread_.joinable()) thread_.join();
    if (listenSock_ != ~uintptr_t(0)) {
        closesocket(static_cast<SOCKET>(listenSock_));
        listenSock_ = ~uintptr_t(0);
    }
    if (wakeSendSock_ != ~uintptr_t(0)) {
        closesocket(static_cast<SOCKET>(wakeSendSock_));
        wakeSendSock_ = ~uintptr_t(0);
    }
    if (wakeRecvSock_ != ~uintptr_t(0)) {
        closesocket(static_cast<SOCKET>(wakeRecvSock_));
        wakeRecvSock_ = ~uintptr_t(0);
    }
    running_.store(false);
    if (wsaStarted_) {
        WSACleanup();
        wsaStarted_ = false;
    }
}

void LocalHttpServer::serverLoop() {
    SOCKET ls = static_cast<SOCKET>(listenSock_);
    SOCKET wr = static_cast<SOCKET>(wakeRecvSock_);
    std::vector<ConnState> conns;

    while (!stopRequested_.load()) {
        std::vector<WSAPOLLFD> pfds;
        pfds.reserve(2 + conns.size());
        pfds.push_back(WSAPOLLFD{ls, POLLRDNORM, 0});
        if (wr != INVALID_SOCKET) {
            pfds.push_back(WSAPOLLFD{wr, POLLRDNORM, 0});
        }
        for (const auto& c : conns) {
            SHORT ev = (!c.outBuf.empty() && !c.closingAfterSend) ? POLLWRNORM : POLLRDNORM;
            pfds.push_back(WSAPOLLFD{c.sock, ev, 0});
        }

        // Wait cleanly (1000ms fallback for slowloris timeout checks when conns active; -1 when idle!)
        int timeoutMs = conns.empty() ? 60000 : 500;
        int rc = WSAPoll(pfds.data(), static_cast<ULONG>(pfds.size()), timeoutMs);
        int64_t nowMs = static_cast<int64_t>(NowMonotonicMs());

        if (stopRequested_.load()) break;
        if (rc < 0) continue;

        size_t baseIdx = 1 + ((wr != INVALID_SOCKET) ? 1 : 0);
        if (wr != INVALID_SOCKET && (pfds[1].revents & POLLRDNORM)) {
            char tmp[32];
            recv(wr, tmp, sizeof(tmp), 0);
        }

        if (pfds[0].revents & POLLRDNORM) {
            for (;;) {
                SOCKET cs = accept(ls, nullptr, nullptr);
                if (cs == INVALID_SOCKET) break;
                u_long nb = 1;
                ioctlsocket(cs, FIONBIO, &nb);
                if (conns.size() >= 32) {
                    closesocket(cs);
                    continue;
                }
                ConnState st;
                st.sock = cs;
                st.createdMs = nowMs;
                st.lastActivityMs = nowMs;
                conns.push_back(std::move(st));
            }
        }

        for (size_t i = conns.size(); i-- > 0;) {
            bool closeConn = false;
            ConnState& c = conns[i];
            SHORT rev = (i < pfds.size() - baseIdx) ? pfds[baseIdx + i].revents : 0;

            if (rev & (POLLERR | POLLHUP | POLLNVAL)) {
                closeConn = true;
            } else if (c.closingAfterSend) {
                if (rev & POLLRDNORM) {
                    char drain[2048];
                    for (int k = 0; k < 8; ++k) {
                        int n = recv(c.sock, drain, sizeof(drain), 0);
                        if (n <= 0) {
                            if (n == 0 || WSAGetLastError() != WSAEWOULDBLOCK) closeConn = true;
                            break;
                        }
                    }
                }
                if (nowMs >= c.closeDeadlineMs) closeConn = true;
            } else if (c.outBuf.empty()) {
                if (rev & POLLRDNORM) {
                    char buf[2048];
                    int n = recv(c.sock, buf, sizeof(buf), 0);
                    if (n <= 0) {
                        if (n == 0 || WSAGetLastError() != WSAEWOULDBLOCK) closeConn = true;
                    } else {
                        c.lastActivityMs = nowMs;
                        c.inBuf.append(buf, static_cast<size_t>(n));
                        if (c.inBuf.size() > kMaxHeaderBytes + kMaxBodyBytes) {
                            finishConnWithJson(c, 413, R"({"ok":false,"error":"payload too large"})");
                        } else {
                            int errCode = 0;
                            std::string errJson;
                            if (!c.headerParsed) {
                                if (parseHeaders(c, errCode, errJson)) {
                                    if (errCode != 0) {
                                        finishConnWithJson(c, errCode, errJson);
                                    }
                                }
                            }
                            if (c.headerParsed && c.outBuf.empty()) {
                                size_t bodyHave = c.inBuf.size() - c.headerEnd;
                                if (bodyHave > kMaxBodyBytes) {
                                    finishConnWithJson(c, 413, R"({"ok":false,"error":"payload too large"})");
                                } else if (bodyHave >= c.contentLength) {
                                    processParsedRequest(c, port_, token_, handler_);
                                }
                            }
                        }
                    }
                } else if ((nowMs - c.lastActivityMs) >= kConnTimeoutMs || (nowMs - c.createdMs) >= kConnTimeoutMs) {
                    finishConnWithJson(c, 408, R"({"ok":false,"error":"request timeout"})");
                }
            }

            if (!closeConn && !c.closingAfterSend && !c.outBuf.empty()) {
                int rem = static_cast<int>(c.outBuf.size() - c.outSent);
                int sent = send(c.sock, c.outBuf.data() + c.outSent, rem, 0);
                if (sent > 0) {
                    c.outSent += static_cast<size_t>(sent);
                    c.lastActivityMs = nowMs;
                    if (c.outSent >= c.outBuf.size()) {
                        // Drain unread request bytes (e.g. 413 oversized POST body) so Winsock emits FIN, not TCP RST
                        shutdown(c.sock, SD_SEND);
                        char drain[2048];
                        for (int k = 0; k < 16; ++k) {
                            int dn = recv(c.sock, drain, sizeof(drain), 0);
                            if (dn == 0) { closeConn = true; break; }
                            if (dn < 0) {
                                if (WSAGetLastError() != WSAEWOULDBLOCK) closeConn = true;
                                break;
                            }
                        }
                        if (!closeConn) {
                            c.closingAfterSend = true;
                            c.closeDeadlineMs = nowMs + 250;
                        }
                    }
                } else if (WSAGetLastError() != WSAEWOULDBLOCK) {
                    closeConn = true;
                } else if ((nowMs - c.lastActivityMs) >= kConnTimeoutMs) {
                    closeConn = true;
                }
            }

            if (closeConn) {
                closesocket(c.sock);
                conns.erase(conns.begin() + static_cast<ptrdiff_t>(i));
            }
        }
    }

    for (auto& c : conns) closesocket(c.sock);
}

}  // namespace ff
