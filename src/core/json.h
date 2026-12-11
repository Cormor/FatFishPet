#pragma once
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace ff {

struct Json {
    enum Type { Null, Bool, Number, String, Array, Object };
    Type type = Null;
    bool b = false;
    double n = 0.0;
    bool isIntVal = false;
    int64_t i64 = 0;
    std::string s;
    std::vector<Json> a;
    std::map<std::string, Json, std::less<>> o;

    Json();
    Json(const Json& other);
    Json(Json&& other) noexcept;
    Json& operator=(const Json& other);
    Json& operator=(Json&& other) noexcept;
    ~Json();

    Json(std::nullptr_t);
    Json(bool v);
    Json(int v);
    Json(int64_t v);
    Json(uint32_t v);
    Json(uint64_t v);
    Json(double v);
    Json(const char* v);
    Json(std::string v);

    static Json array(std::vector<Json> v = {});
    static Json object(std::map<std::string, Json, std::less<>> v = {});

    bool isNull() const { return type == Null; }
    bool isBool() const { return type == Bool; }
    bool isNumber() const { return type == Number; }
    bool isString() const { return type == String; }
    bool isArray() const { return type == Array; }
    bool isObject() const { return type == Object; }

    bool has(const char* k) const;
    bool has(const std::string& k) const;
    const Json& get(const char* k) const;
    const Json& get(const std::string& k) const;
    Json& operator[](const char* k);
    Json& operator[](const std::string& k);

    bool asBool(bool def = false) const { return type == Bool ? b : def; }
    double asNum(double def = 0.0) const { return type == Number ? n : def; }
    int asInt(int def = 0) const;
    int64_t asInt64(int64_t def = 0) const;
    std::string asStr(const char* def = "") const;
    std::string asStr(const std::string& def) const;

    static void appendEscaped(std::string& out, const std::string& str);
    void dumpTo(std::string& out, int indent = -1, int level = 0) const;
    std::string dump(int indent = -1) const;

    bool operator==(const Json& other) const;
    bool operator!=(const Json& other) const { return !(*this == other); }
};

class JsonParser {
public:
    static bool isValidUtf8(const std::string& s);
    static bool parse(const std::string& text, Json& out);
};

}  // namespace ff
