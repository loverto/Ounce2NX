// Ounce2NX settings app (homebrew NRO). Lists the games under
// sdmc:/switch/ounce2nx/games and edits each one's settings.ini. It does not
// start games: every game is its own installed title on the home screen.
#include <borealis.hpp>

#include <cstdlib>
#include <cstring>
#include <string_view>

#include "locale.hpp"

#include "games.hpp"
#include "kit.hpp"
#include "screens.hpp"
#include "script.hpp"

#ifdef __SWITCH__
#include <switch.h>

#include <vector>

namespace
{
// Use the Nintendo fonts already resident on the console. The language's
// preferred face comes first so shared Han glyphs use the correct forms.
void useSystemFont(std::string_view locale)
{
    if (locale == "zh-Hans") {
        return; // Borealis already uses this as the primary face.
    }
    const auto type = locale == "zh-Hant" ? PlSharedFontType_ChineseTraditional :
        locale == "ko" ? PlSharedFontType_KO : PlSharedFontType_Standard;
    PlFontData fontData;
    if (R_FAILED(plGetSharedFontByType(&fontData, type))) return;

    std::vector<int> fallbacks;
    auto fallback = [&](const std::string& name) {
        int handle = brls::Application::getFont(name);
        if (handle != brls::FONT_INVALID) fallbacks.push_back(handle);
    };
    // Keep original handles before replacing Borealis's default alias.
    for (const std::string& name :
         {brls::FONT_REGULAR, brls::FONT_CHINESE_SIMPLIFIED,
          brls::FONT_CHINESE_SIMPLIFIED_EXT, brls::FONT_CHINESE_TRADITIONAL,
          brls::FONT_KOREAN_REGULAR, brls::FONT_SWITCH_ICONS, brls::FONT_MATERIAL_ICONS}) {
        fallback(name);
    }
    // The shared font memory is the system's and stays mapped.
    if (!brls::Application::loadFontFromMemory(brls::FONT_CHINESE_SIMPLIFIED, fontData.address,
                                               fontData.size, false)) {
        return;
    }
    NVGcontext* vg = brls::Application::getNVGContext();
    int font = brls::Application::getFont(brls::FONT_CHINESE_SIMPLIFIED);
    for (int handle : fallbacks) {
        nvgAddFallbackFontId(vg, font, handle);
    }
}
}
#endif

int main(int argc, char* argv[])
{
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "-d") == 0) {
            brls::Logger::setLogLevel(brls::LogLevel::LOG_DEBUG);
        }
    }
    o2n::ui::loadGames();

    // The Switch wrapper initializes set before main.
    const char* requested = std::getenv("O2N_UI_LANG");
#ifdef __SWITCH__
    u64 code = 0;
    char language[sizeof(code) + 1] = {};
    if ((!requested || !*requested) && R_SUCCEEDED(setGetSystemLanguage(&code))) {
        std::memcpy(language, &code, sizeof(code));
        requested = language;
    }
#else
    if (!requested) requested = std::getenv("LC_ALL");
    if (!requested || !*requested) requested = std::getenv("LC_MESSAGES");
    if (!requested || !*requested) requested = std::getenv("LANG");
#endif
    const std::string_view locale = o2n::ui::settingsLocale(requested ? requested : "");
    brls::Platform::APP_LOCALE_DEFAULT = locale;
    if (!brls::Application::init()) {
        brls::Logger::error("borealis did not start");
        return EXIT_FAILURE;
    }
    brls::Application::createWindow("Ounce2NX settings");
#ifdef __SWITCH__
    useSystemFont(locale);
#endif
    o2n::ui::applyStyle();
    brls::Application::getPlatform()->setThemeVariant(brls::ThemeVariant::DARK);
    brls::Application::setGlobalQuit(true); // + exits, as in other homebrew

    brls::Application::pushActivity(o2n::ui::mainActivity());
    o2n::ui::script::start();

    while (brls::Application::mainLoop()) {
    }
    return o2n::ui::script::passed() ? EXIT_SUCCESS : EXIT_FAILURE;
}
