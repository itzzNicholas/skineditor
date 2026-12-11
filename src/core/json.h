// Tiny JSON value / parser / writer (enough for project files, settings and GitHub API replies).
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace sk {

class Json {
public:
    enum Type { Null, Bool, Number, String, Array, Object };

    Json() = default;
    Json(bool v) : t_(Bool), b_(v) {}
    Json(int v) : t_(Number), n_(v) {}
    Json(int64_t v) : t_(Number), n_((double)v) {}
    Json(double v) : t_(Number), n_(v) {}
    Json(const char* v) : t_(String), s_(v) {}
    Json(std::string v) : t_(String), s_(std::move(v)) {}

    static Json array() { Json j; j.t_ = Array; return j; }
    static Json object() { Json j; j.t_ = Object; return j; }

    Type type() const { return t_; }
    bool isNull() const { return t_ == Null; }
    bool isObject() const { return t_ == Object; }
    bool isArray() const { return t_ == Array; }
    bool isString() const { return t_ == String; }
    bool isNumber() const { return t_ == Number; }

    // Object access
    Json& set(const std::string& key, Json v);
    const Json* find(const std::string& key) const;
    bool has(const std::string& key) const { return find(key) != nullptr; }
    const Json& operator[](const std::string& key) const;  // returns a Null json when missing
    std::string str(const std::string& key, const std::string& def = "") const;
    double num(const std::string& key, double def = 0) const;
    int integer(const std::string& key, int def = 0) const { return (int)num(key, def); }
    bool boolean(const std::string& key, bool def = false) const;

    // Array access
    Json& push(Json v);
    size_t size() const { return t_ == Array ? a_.size() : t_ == Object ? o_.size() : 0; }
    const Json& at(size_t i) const;
    const std::vector<Json>& items() const { return a_; }
    const std::vector<std::pair<std::string, Json>>& members() const { return o_; }

    // Scalars
    bool asBool(bool def = false) const { return t_ == Bool ? b_ : def; }
    double asNumber(double def = 0) const { return t_ == Number ? n_ : def; }
    const std::string& asString() const { return s_; }

    std::string dump(bool pretty = false) const;
    static Json parse(const std::string& text, bool* ok = nullptr);

private:
    void dumpTo(std::string& out, bool pretty, int depth) const;
    Type t_ = Null;
    bool b_ = false;
    double n_ = 0;
    std::string s_;
    std::vector<Json> a_;
    std::vector<std::pair<std::string, Json>> o_;
};

}  // namespace sk
