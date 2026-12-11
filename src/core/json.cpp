#include "json.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <locale.h>

namespace ff {

namespace {

_locale_t GetCLocale() {
    static _locale_t s_loc = _create_locale(LC_NUMERIC, "C");
    return s_loc;
}

bool ParseInt64Strict(const char* start, const char* end, int64_t& out) {
    if (start >= end) return false;
    bool neg = false;
    const char* p = start;
    if (*p == '-') { neg = true; ++p; }
    if (p >= end) return false;
    uint64_t acc = 0;
    const uint64_t limit = neg ? (static_cast<uint64_t>(std::numeric_limits<int64_t>::max()) + 1ULL)
                               : static_cast<uint64_t>(std::numeric_limits<int64_t>::max());
    while (p < end) {
        char c = *p++;
        if (c < '0' || c > '9') return false;
        uint64_t d = static_cast<uint64_t>(c - '0');
        if (acc > (limit - d) / 10ULL) return false;
        acc = acc * 10ULL + d;
    }
    if (neg) {
        if (acc == static_cast<uint64_t>(std::numeric_limits<int64_t>::max()) + 1ULL) {
            out = std::numeric_limits<int64_t>::min();
        } else {
            out = -static_cast<int64_t>(acc);
        }
    } else {
        out = static_cast<int64_t>(acc);
    }
    return true;
}

}  // namespace

Json::Json() = default;
Json::Json(const Json& other) = default;
Json::Json(Json&& other) noexcept = default;
Json& Json::operator=(const Json& other) = default;
Json& Json::operator=(Json&& other) noexcept = default;
Json::~Json() = default;

Json::Json(std::nullptr_t) : type(Null) {}
Json::Json(bool v) : type(Bool), b(v) {}
Json::Json(int v) : type(Number), n(static_cast<double>(v)), isIntVal(true), i64(v) {}
Json::Json(int64_t v) : type(Number), n(static_cast<double>(v)), isIntVal(true), i64(v) {}
Json::Json(uint32_t v) : type(Number), n(static_cast<double>(v)), isIntVal(true), i64(static_cast<int64_t>(v)) {}
Json::Json(uint64_t v)
    : type(Number),
      n(static_cast<double>(v)),
      isIntVal(v <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max())),
      i64(static_cast<int64_t>(v)) {}
Json::Json(double v) : type(std::isfinite(v) ? Number : Null), n(std::isfinite(v) ? v : 0.0) {}
Json::Json(const char* v) : type(String), s(v ? v : "") {}
Json::Json(std::string v) : type(String), s(std::move(v)) {}

Json Json::array(std::vector<Json> v) {
    Json j;
    j.type = Array;
    j.a = std::move(v);
    return j;
}

Json Json::object(std::map<std::string, Json, std::less<>> v) {
    Json j;
    j.type = Object;
    j.o = std::move(v);
    return j;
}

bool Json::has(const char* k) const {
    return type == Object && k && o.find(std::string_view(k)) != o.end();
}

bool Json::has(const std::string& k) const {
    return type == Object && o.find(k) != o.end();
}

const Json& Json::get(const char* k) const {
    static const Json kNull;
    if (type != Object || !k) return kNull;
    auto it = o.find(std::string_view(k));
    return it == o.end() ? kNull : it->second;
}

const Json& Json::get(const std::string& k) const {
    static const Json kNull;
    if (type != Object) return kNull;
    auto it = o.find(k);
    return it == o.end() ? kNull : it->second;
}

Json& Json::operator[](const char* k) {
    if (type != Object) {
        type = Object;
        o.clear();
    }
    auto it = o.find(std::string_view(k ? k : ""));
    if (it != o.end()) return it->second;
    return o.emplace(k ? k : "", Json()).first->second;
}

Json& Json::operator[](const std::string& k) {
    if (type != Object) {
        type = Object;
        o.clear();
    }
    return o[k];
}

int Json::asInt(int def) const {
    if (type != Number) return def;
    if (isIntVal) {
        if (i64 < std::numeric_limits<int>::min() || i64 > std::numeric_limits<int>::max()) return def;
        return static_cast<int>(i64);
    }
    if (!std::isfinite(n) || n < static_cast<double>(std::numeric_limits<int>::min()) ||
        n > static_cast<double>(std::numeric_limits<int>::max())) return def;
    return static_cast<int>(n);
}

int64_t Json::asInt64(int64_t def) const {
    if (type != Number) return def;
    if (isIntVal) return i64;
    if (!std::isfinite(n) || n < -9007199254740991.0 || n > 9007199254740991.0) return def;
    return static_cast<int64_t>(n);
}

std::string Json::asStr(const char* def) const {
    return type == String ? s : std::string(def ? def : "");
}

std::string Json::asStr(const std::string& def) const {
    return type == String ? s : def;
}

void Json::appendEscaped(std::string& out, const std::string& str) {
    out.push_back('"');
    for (unsigned char c : str) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    static constexpr char kHex[] = "0123456789abcdef";
                    out += "\\u00";
                    out.push_back(kHex[(c >> 4) & 0xF]);
                    out.push_back(kHex[c & 0xF]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
}

void Json::dumpTo(std::string& out, int indent, int level) const {
    switch (type) {
        case Null: out += "null"; break;
        case Bool: out += (b ? "true" : "false"); break;
        case Number: {
            char buf[64]{};
            if (isIntVal) {
                int len = _snprintf_s_l(buf, sizeof(buf), _TRUNCATE, "%lld", GetCLocale(), static_cast<long long>(i64));
                if (len > 0) out.append(buf, static_cast<size_t>(len));
                else out += "0";
            } else {
                if (!std::isfinite(n)) { out += "null"; break; }
                double v = (n == 0.0) ? 0.0 : n;
                int len = _snprintf_s_l(buf, sizeof(buf), _TRUNCATE, "%.15g", GetCLocale(), v);
                if (len > 0) out.append(buf, static_cast<size_t>(len));
                else out += "0";
            }
            break;
        }
        case String: appendEscaped(out, s); break;
        case Array: {
            out.push_back('[');
            for (size_t i = 0; i < a.size(); ++i) {
                if (i) out.push_back(',');
                if (indent >= 0) {
                    out.push_back('\n');
                    out.append(static_cast<size_t>((level + 1) * indent), ' ');
                }
                a[i].dumpTo(out, indent, level + 1);
            }
            if (indent >= 0 && !a.empty()) {
                out.push_back('\n');
                out.append(static_cast<size_t>(level * indent), ' ');
            }
            out.push_back(']');
            break;
        }
        case Object: {
            out.push_back('{');
            bool first = true;
            for (const auto& kv : o) {
                if (!first) out.push_back(',');
                first = false;
                if (indent >= 0) {
                    out.push_back('\n');
                    out.append(static_cast<size_t>((level + 1) * indent), ' ');
                }
                appendEscaped(out, kv.first);
                out += (indent >= 0 ? ": " : ":");
                kv.second.dumpTo(out, indent, level + 1);
            }
            if (indent >= 0 && !o.empty()) {
                out.push_back('\n');
                out.append(static_cast<size_t>(level * indent), ' ');
            }
            out.push_back('}');
            break;
        }
    }
}

std::string Json::dump(int indent) const {
    std::string out;
    dumpTo(out, indent, 0);
    return out;
}

bool Json::operator==(const Json& other) const {
    if (type != other.type) return false;
    switch (type) {
        case Null: return true;
        case Bool: return b == other.b;
        case Number: return (isIntVal && other.isIntVal) ? (i64 == other.i64) : (n == other.n);
        case String: return s == other.s;
        case Array: return a == other.a;
        case Object: return o == other.o;
    }
    return false;
}

namespace {

class ParserImpl {
    const char* p_;
    const char* end_;
    int depth_ = 0;
    static constexpr int kMaxDepth = 64;

    void skipWs() {
        while (p_ < end_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\r' || *p_ == '\n')) ++p_;
    }

    static bool hex4(const char* s, uint32_t& out) {
        out = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s[i];
            out <<= 4;
            if (c >= '0' && c <= '9') out |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') out |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') out |= static_cast<uint32_t>(c - 'A' + 10);
            else return false;
        }
        return true;
    }

    static void appendUtf8(std::string& out, uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0x10FFFF) {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parseString(std::string& out) {
        if (p_ >= end_ || *p_ != '"') return false;
        ++p_;
        out.clear();
        while (p_ < end_) {
            unsigned char c = static_cast<unsigned char>(*p_++);
            if (c == '"') return true;
            if (c < 0x20) return false;
            if (c == '\\') {
                if (p_ >= end_) return false;
                char e = *p_++;
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        if (end_ - p_ < 4) return false;
                        uint32_t cp = 0;
                        if (!hex4(p_, cp)) return false;
                        p_ += 4;
                        if (cp >= 0xD800 && cp <= 0xDBFF) {
                            if (end_ - p_ >= 6 && p_[0] == '\\' && p_[1] == 'u') {
                                uint32_t low = 0;
                                if (hex4(p_ + 2, low) && low >= 0xDC00 && low <= 0xDFFF) {
                                    p_ += 6;
                                    cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                                } else {
                                    cp = 0xFFFD;
                                }
                            } else {
                                cp = 0xFFFD;
                            }
                        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                            cp = 0xFFFD;
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default: return false;
                }
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
        return false;
    }

public:
    ParserImpl(const char* data, size_t len) : p_(data), end_(data + len) {
        if (len >= 3 && static_cast<unsigned char>(p_[0]) == 0xEF &&
            static_cast<unsigned char>(p_[1]) == 0xBB &&
            static_cast<unsigned char>(p_[2]) == 0xBF) {
            p_ += 3;
        }
    }

    bool parseValue(Json& out) {
        if (++depth_ > kMaxDepth) return false;
        skipWs();
        if (p_ >= end_) { --depth_; return false; }
        bool ok = false;
        char c = *p_;
        if (c == 'n') {
            if (end_ - p_ >= 4 && p_[1] == 'u' && p_[2] == 'l' && p_[3] == 'l') {
                p_ += 4; out = Json(nullptr); ok = true;
            }
        } else if (c == 't') {
            if (end_ - p_ >= 4 && p_[1] == 'r' && p_[2] == 'u' && p_[3] == 'e') {
                p_ += 4; out = Json(true); ok = true;
            }
        } else if (c == 'f') {
            if (end_ - p_ >= 5 && p_[1] == 'a' && p_[2] == 'l' && p_[3] == 's' && p_[4] == 'e') {
                p_ += 5; out = Json(false); ok = true;
            }
        } else if (c == '"') {
            out = Json(); out.type = Json::String;
            ok = parseString(out.s);
        } else if (c == '[') {
            ++p_;
            out = Json::array();
            skipWs();
            if (p_ < end_ && *p_ == ']') { ++p_; ok = true; }
            else {
                while (p_ < end_) {
                    Json item;
                    if (!parseValue(item)) break;
                    out.a.push_back(std::move(item));
                    skipWs();
                    if (p_ < end_ && *p_ == ',') { ++p_; continue; }
                    if (p_ < end_ && *p_ == ']') { ++p_; ok = true; }
                    break;
                }
            }
        } else if (c == '{') {
            ++p_;
            out = Json::object();
            skipWs();
            if (p_ < end_ && *p_ == '}') { ++p_; ok = true; }
            else {
                while (p_ < end_) {
                    skipWs();
                    std::string k;
                    if (!parseString(k)) break;
                    skipWs();
                    if (p_ >= end_ || *p_ != ':') break;
                    ++p_;
                    Json val;
                    if (!parseValue(val)) break;
                    out.o[std::move(k)] = std::move(val);
                    skipWs();
                    if (p_ < end_ && *p_ == ',') { ++p_; continue; }
                    if (p_ < end_ && *p_ == '}') { ++p_; ok = true; }
                    break;
                }
            }
        } else if (c == '-' || (c >= '0' && c <= '9')) {
            const char* start = p_;
            bool isFloat = false;
            if (*p_ == '-') ++p_;
            if (p_ < end_ && *p_ == '0') ++p_;
            else if (p_ < end_ && *p_ >= '1' && *p_ <= '9') {
                while (p_ < end_ && *p_ >= '0' && *p_ <= '9') ++p_;
            } else { --depth_; return false; }
            if (p_ < end_ && *p_ == '.') {
                isFloat = true;
                ++p_;
                if (p_ >= end_ || *p_ < '0' || *p_ > '9') { --depth_; return false; }
                while (p_ < end_ && *p_ >= '0' && *p_ <= '9') ++p_;
            }
            if (p_ < end_ && (*p_ == 'e' || *p_ == 'E')) {
                isFloat = true;
                ++p_;
                if (p_ < end_ && (*p_ == '+' || *p_ == '-')) ++p_;
                if (p_ >= end_ || *p_ < '0' || *p_ > '9') { --depth_; return false; }
                while (p_ < end_ && *p_ >= '0' && *p_ <= '9') ++p_;
            }
            if (!isFloat) {
                int64_t iv = 0;
                if (ParseInt64Strict(start, p_, iv)) {
                    out = Json(iv);
                    ok = true;
                }
            }
            if (!ok) {
                std::string tok(start, static_cast<size_t>(p_ - start));
                char* ep = nullptr;
                double dv = _strtod_l(tok.c_str(), &ep, GetCLocale());
                if (ep == tok.c_str() + tok.size() && std::isfinite(dv)) {
                    out = Json(dv);
                    ok = true;
                }
            }
        }
        --depth_;
        return ok;
    }

    bool atEnd() {
        skipWs();
        return p_ == end_;
    }
};

}  // namespace

bool JsonParser::isValidUtf8(const std::string& s) {
    size_t i = 0, n = s.size();
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) { ++i; continue; }
        int need = 0;
        uint32_t cp = 0, minCp = 0;
        if ((c & 0xE0) == 0xC0) { need = 1; cp = c & 0x1F; minCp = 0x80; }
        else if ((c & 0xF0) == 0xE0) { need = 2; cp = c & 0x0F; minCp = 0x800; }
        else if ((c & 0xF8) == 0xF0) { need = 3; cp = c & 0x07; minCp = 0x10000; }
        else return false;
        if (i + static_cast<size_t>(need) >= n) return false;
        for (int k = 1; k <= need; ++k) {
            unsigned char cc = static_cast<unsigned char>(s[i + k]);
            if ((cc & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (cp < minCp || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
        i += static_cast<size_t>(need + 1);
    }
    return true;
}

bool JsonParser::parse(const std::string& text, Json& out) {
    if (!isValidUtf8(text)) return false;
    ParserImpl parser(text.data(), text.size());
    if (!parser.parseValue(out)) return false;
    return parser.atEnd();
}

}  // namespace ff
