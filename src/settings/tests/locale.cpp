// Run on the host: c++ -std=c++17 src/settings/tests/locale.cpp -o /tmp/o2n-locale-test
#include "../locale.hpp"

#include <cassert>
#include <utility>

int main()
{
    using o2n::ui::settingsLocale;
    using Case = std::pair<std::string_view, std::string_view>;
    // All SetLanguage codes supported by libnx plus desktop locale variants.
    const Case cases[] = {
        {"ja", "ja"}, {"en-US", "en-US"}, {"fr", "fr"}, {"de", "de"},
        {"it", "it"}, {"es", "es"}, {"zh-CN", "zh-Hans"}, {"ko", "ko"},
        {"nl", "nl"}, {"pt", "pt"}, {"ru", "ru"}, {"zh-TW", "zh-Hant"},
        {"en-GB", "en-US"}, {"fr-CA", "fr"}, {"es-419", "es"},
        {"zh-Hans", "zh-Hans"}, {"zh-Hant", "zh-Hant"}, {"pt-BR", "pt"},
        {"zh_HK.UTF-8", "zh-Hant"}, {"zh_SG", "zh-Hans"}, {"zh-hant-hk", "zh-Hant"},
        {"DE_de.UTF-8", "de"}, {"fr_CA.UTF-8", "fr"}, {"pt_PT@euro", "pt"},
        {"", "en-US"}, {"C.UTF-8", "en-US"}, {"ar-SY", "en-US"},
        {"pl-PL", "en-US"}, {"fruity", "en-US"},
    };
    for (const auto& [tag, want] : cases) {
        auto ui = settingsLocale(tag);
        assert(ui == want);
        assert(o2n::ui::resourceLocale(ui, false) == want);
        assert(o2n::ui::resourceLocale(ui, true) == std::string(want) + "-title");
    }
}
