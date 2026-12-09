#include <borealis/core/i18n.hpp>

#include <string>
#include <string_view>

namespace
{
// The model's only format argument is an unsigned number. Refuse any
// other '%' directive (and a different arity) before passing it to C.
std::size_t unsignedFields(std::string_view format)
{
    std::size_t count = 0;
    for (std::size_t pos = format.find('%'); pos != format.npos; pos = format.find('%', pos + 2)) {
        if (pos + 1 >= format.size() || format[pos + 1] != 'u')
            return std::string_view::npos;
        ++count;
    }
    return count;
}
}

extern "C" const char* o2n_settings_message(const char* key, const char* english)
{
    thread_local std::string text;
    const std::string path = std::string("o2n_settings/settings_model/") + key;
    text = brls::getStr(path);
    if (text == path || unsignedFields(text) != unsignedFields(english))
        return english;
    return text.c_str();
}
