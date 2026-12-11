#include "i18n.h"

namespace sk {

static Lang g_lang = Lang::English;

void setLanguage(Lang l) { g_lang = l; }
Lang language() { return g_lang; }
const char* langCode(Lang l) { return l == Lang::Italian ? "it" : "en"; }
Lang langFromCode(const std::string& c) { return c == "it" ? Lang::Italian : Lang::English; }

const char* tr(const char* en) {
    if (g_lang == Lang::English || !en) return en;
    const auto& t = italianTable();
    auto it = t.find(en);
    return it == t.end() ? en : it->second;
}

const char* trId(const char* en, const char* id) {
    thread_local std::string ring[16];
    thread_local int pos = 0;
    std::string& s = ring[pos++ & 15];
    s = tr(en);
    s += "##";
    s += id;
    return s.c_str();
}

}  // namespace sk
