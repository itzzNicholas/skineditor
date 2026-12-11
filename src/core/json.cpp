#include "json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace sk {

static const Json kNull;

Json& Json::set(const std::string& key, Json v) {
    if (t_ != Object) {
        *this = Json::object();
    }
    for (auto& m : o_)
        if (m.first == key) {
            m.second = std::move(v);
            return m.second;
        }
    o_.emplace_back(key, std::move(v));
    return o_.back().second;
}

const Json* Json::find(const std::string& key) const {
    if (t_ != Object) return nullptr;
    for (auto& m : o_)
        if (m.first == key) return &m.second;
    return nullptr;
}

const Json& Json::operator[](const std::string& key) const {
    const Json* j = find(key);
    return j ? *j : kNull;
}

std::string Json::str(const std::string& key, const std::string& def) const {
    const Json* j = find(key);
    return (j && j->t_ == String) ? j->s_ : def;
}
double Json::num(const std::string& key, double def) const {
    const Json* j = find(key);
    return (j && j->t_ == Number) ? j->n_ : def;
}
bool Json::boolean(const std::string& key, bool def) const {
    const Json* j = find(key);
    return (j && j->t_ == Bool) ? j->b_ : def;
}

Json& Json::push(Json v) {
    if (t_ != Array) *this = Json::array();
    a_.push_back(std::move(v));
    return a_.back();
}

const Json& Json::at(size_t i) const { return (t_ == Array && i < a_.size()) ? a_[i] : kNull; }

// ---- Writer -----------------------------------------------------------------------------

static void escapeTo(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char b[8];
                    std::snprintf(b, sizeof b, "\\u%04x", c);
                    out += b;
                } else {
                    out += (char)c;
                }
        }
    }
    out += '"';
}

void Json::dumpTo(std::string& out, bool pretty, int depth) const {
    auto nl = [&](int d) {
        if (!pretty) return;
        out += '\n';
        out.append((size_t)d * 2, ' ');
    };
    switch (t_) {
        case Null: out += "null"; break;
        case Bool: out += b_ ? "true" : "false"; break;
        case Number: {
            char b[48];
            if (std::floor(n_) == n_ && std::fabs(n_) < 9e15)
                std::snprintf(b, sizeof b, "%lld", (long long)n_);
            else
                std::snprintf(b, sizeof b, "%.9g", n_);
            out += b;
            break;
        }
        case String: escapeTo(out, s_); break;
        case Array:
            out += '[';
            for (size_t i = 0; i < a_.size(); i++) {
                if (i) out += ',';
                nl(depth + 1);
                a_[i].dumpTo(out, pretty, depth + 1);
            }
            if (!a_.empty()) nl(depth);
            out += ']';
            break;
        case Object:
            out += '{';
            for (size_t i = 0; i < o_.size(); i++) {
                if (i) out += ',';
                nl(depth + 1);
                escapeTo(out, o_[i].first);
                out += pretty ? ": " : ":";
                o_[i].second.dumpTo(out, pretty, depth + 1);
            }
            if (!o_.empty()) nl(depth);
            out += '}';
            break;
    }
}

std::string Json::dump(bool pretty) const {
    std::string out;
    dumpTo(out, pretty, 0);
    return out;
}

// ---- Parser -----------------------------------------------------------------------------

namespace {
struct Parser {
    const std::string& s;
    size_t i = 0;
    bool ok = true;
    int depth = 0;
    explicit Parser(const std::string& str) : s(str) {}

    void ws() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) i++;
    }
    bool eat(char c) {
        ws();
        if (i < s.size() && s[i] == c) {
            i++;
            return true;
        }
        return false;
    }
    static void utf8(std::string& o, unsigned cp) {
        if (cp < 0x80) {
            o += (char)cp;
        } else if (cp < 0x800) {
            o += (char)(0xC0 | (cp >> 6));
            o += (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            o += (char)(0xE0 | (cp >> 12));
            o += (char)(0x80 | ((cp >> 6) & 0x3F));
            o += (char)(0x80 | (cp & 0x3F));
        } else {
            o += (char)(0xF0 | (cp >> 18));
            o += (char)(0x80 | ((cp >> 12) & 0x3F));
            o += (char)(0x80 | ((cp >> 6) & 0x3F));
            o += (char)(0x80 | (cp & 0x3F));
        }
    }
    unsigned hex4() {
        if (i + 4 > s.size()) {
            ok = false;
            return 0;
        }
        unsigned v = 0;
        for (int k = 0; k < 4; k++) {
            char c = s[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= c - '0';
            else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
            else ok = false;
        }
        return v;
    }
    std::string string() {
        std::string o;
        if (!eat('"')) {
            ok = false;
            return o;
        }
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c != '\\') {
                o += c;
                continue;
            }
            if (i >= s.size()) {
                ok = false;
                return o;
            }
            char e = s[i++];
            switch (e) {
                case 'n': o += '\n'; break;
                case 'r': o += '\r'; break;
                case 't': o += '\t'; break;
                case 'b': o += '\b'; break;
                case 'f': o += '\f'; break;
                case 'u': {
                    unsigned cp = hex4();
                    if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                        i += 2;
                        unsigned lo = hex4();
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(o, cp);
                    break;
                }
                default: o += e;
            }
        }
        if (i >= s.size()) ok = false;
        else i++;
        return o;
    }
    Json value() {
        ws();
        if (i >= s.size() || ++depth > 200) {
            ok = false;
            return Json();
        }
        struct D { int& d; ~D() { d--; } } guard{depth};
        char c = s[i];
        if (c == '{') {
            i++;
            Json o = Json::object();
            if (eat('}')) return o;
            while (ok) {
                std::string k = string();
                if (!eat(':')) { ok = false; break; }
                o.set(k, value());
                if (eat(',')) continue;
                if (!eat('}')) ok = false;
                break;
            }
            return o;
        }
        if (c == '[') {
            i++;
            Json a = Json::array();
            if (eat(']')) return a;
            while (ok) {
                a.push(value());
                if (eat(',')) continue;
                if (!eat(']')) ok = false;
                break;
            }
            return a;
        }
        if (c == '"') return Json(string());
        if (s.compare(i, 4, "true") == 0) { i += 4; return Json(true); }
        if (s.compare(i, 5, "false") == 0) { i += 5; return Json(false); }
        if (s.compare(i, 4, "null") == 0) { i += 4; return Json(); }
        char* end = nullptr;
        double v = std::strtod(s.c_str() + i, &end);
        if (end == s.c_str() + i) {
            ok = false;
            return Json();
        }
        i = (size_t)(end - s.c_str());
        return Json(v);
    }
};
}  // namespace

Json Json::parse(const std::string& text, bool* okOut) {
    Parser p(text);
    Json v = p.value();
    p.ws();
    bool ok = p.ok && p.i == text.size();
    if (okOut) *okOut = ok;
    return ok ? v : Json();
}

}  // namespace sk
