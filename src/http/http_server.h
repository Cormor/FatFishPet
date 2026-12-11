#pragma once
#include "../core/json.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>

namespace ff {

struct HttpResponse {
    int status = 200;
    std::string bodyJson;
};

using HttpRouteHandler = std::function<HttpResponse(const std::string& method, const std::string& path, const Json* bodyOrNull)>;

class LocalHttpServer {
public:
    ~LocalHttpServer();

    bool start(uint16_t port, const std::string& token, HttpRouteHandler handler, std::string& errOut);
    void stop();

    uint16_t port() const { return port_; }
    bool isRunning() const { return running_.load(); }

private:
    void serverLoop();
    void wakeLoop();

    uint16_t port_ = 0;
    std::string token_;
    HttpRouteHandler handler_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stopRequested_{false};
    bool wsaStarted_ = false;
    uintptr_t listenSock_ = ~uintptr_t(0);
    uintptr_t wakeSendSock_ = ~uintptr_t(0);
    uintptr_t wakeRecvSock_ = ~uintptr_t(0);
    std::thread thread_;
};

}  // namespace ff
