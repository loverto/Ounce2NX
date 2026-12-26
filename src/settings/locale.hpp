#pragma once

#include <string>
#include <string_view>

namespace o2n::ui
{
std::string profileText(std::string_view source);
// The 18 libnx language codes map to the 12 Switch language families. Keep
// region variants on the same complete catalog except the two Chinese scripts.
inline std::string_view settingsLocale(std::string_view requested)
{
    std::string tag(requested.substr(0, requested.find_first_of(".@")));
    for (char& c : tag) {
        if (c == '_') c = '-';
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    }
    auto matches = [&](std::string_view language) {
        return tag == language || (tag.size() > language.size() &&
            tag[language.size()] == '-' && tag.compare(0, language.size(), language) == 0);
    };
    if (matches("zh-hant") || matches("zh-tw") || matches("zh-hk") || matches("zh-mo")) {
        return "zh-Hant";
    }
    if (matches("zh")) return "zh-Hans";
    for (std::string_view lang : {"de", "es", "fr", "it", "ja", "ko", "nl", "pt", "ru"}) {
        if (matches(lang)) return lang;
    }
    return "en-US";
}

// A title owns the return path. Its + action and exit question say
// "Start game", while opening the NRO directly must still say "Exit".
inline std::string resourceLocale(std::string_view locale, bool fromTitle)
{
    return std::string(locale) + (fromTitle ? "-title" : "");
}
} // namespace o2n::ui
