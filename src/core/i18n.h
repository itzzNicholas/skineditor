// Tiny translation layer: the English text is the key. English is the default language.
#pragma once
#include <string>
#include <unordered_map>

namespace sk {

enum class Lang : int { English = 0, Italian = 1 };

void setLanguage(Lang l);
Lang language();
const char* langCode(Lang l);        // "en" / "it"
Lang langFromCode(const std::string& code);

// Returns the translation of an English UI string (or the string itself).
const char* tr(const char* english);
// "Label##id": translated label with a stable ImGui id.
const char* trId(const char* english, const char* id);

const std::unordered_map<std::string, const char*>& italianTable();

}  // namespace sk
