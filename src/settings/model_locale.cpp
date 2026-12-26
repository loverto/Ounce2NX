#include <borealis/core/i18n.hpp>

#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace
{
// Only the model's bare %u and %s are allowed, with the same argument
// types in the same order. o2n_snprintf reads the arguments directly.
bool sameFormat(std::string_view text, std::string_view english)
{
    for (;;) {
        const auto i = text.find('%');
        const auto j = english.find('%');
        if (i == text.npos || j == english.npos)
            return i == j;
        if (i + 1 == text.size() || j + 1 == english.size() ||
            (text[i + 1] != 'u' && text[i + 1] != 's') || text[i + 1] != english[j + 1])
            return false;
        text.remove_prefix(i + 2);
        english.remove_prefix(j + 2);
    }
}
}

extern "C" const char* o2n_settings_message(const char* key, const char* english)
{
    if (!key)
        return english;
    const std::string path = std::string("o2n_settings/settings_model/") + key;
    auto text = brls::internal::getRawStr(path);
    if (text == path || text.empty() || text.find('\0') != text.npos || !sameFormat(text, english))
        return english;

    // A single snprintf can use both a translated format and a translated
    // name. Intern only fixed catalog strings; rehashing preserves references.
    thread_local std::unordered_set<std::string> messages;
    return messages.insert(std::move(text)).first->c_str();
}

namespace o2n::ui
{
std::string profileText(std::string_view source)
{
    // Game.ini stores the original installed labels. Translate on display
    // only; unknown custom-profile strings are shown as supplied by the author.
    std::string path = "o2n_profile/";
    for (char c : source) {
        if (c == '~') path += "~0";
        else if (c == '/') path += "~1";
        else path += c;
    }
    auto text = brls::internal::getRawStr(path);
    return text == path ? std::string(source) : text;
}
}
