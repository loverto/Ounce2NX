// Ounce2NX settings app (homebrew NRO). Lists the games under
// sdmc:/switch/ounce2nx/games and edits each one's settings.ini. It does not
// start games: every game is its own installed title on the home screen.
#include <borealis.hpp>

#include <cstdlib>
#include <cstring>
#include <string_view>

#include "games.hpp"
#include "kit.hpp"
#include "screens.hpp"
#include "script.hpp"

#ifdef __SWITCH__
#include <switch.h>

#include <vector>

namespace
{
// borealis draws labels in its default font, which on the console is the
// Simplified Chinese system font; its punctuation and accented letters are
// the wide CJK forms. The default name is given the Standard system font
// instead, with the other system fonts as fallbacks. Before the first label:
// borealis keeps the default font from its first use.
void useStandardFont()
{
    PlFontData standard;
    if (R_FAILED(plGetSharedFontByType(&standard, PlSharedFontType_Standard))) {
        return;
    }
    std::vector<int> fallbacks;
    for (const std::string& name :
         {brls::FONT_CHINESE_SIMPLIFIED, brls::FONT_CHINESE_SIMPLIFIED_EXT,
          brls::FONT_CHINESE_TRADITIONAL, brls::FONT_KOREAN_REGULAR, brls::FONT_SWITCH_ICONS,
          brls::FONT_MATERIAL_ICONS}) {
        int handle = brls::Application::getFont(name);
        if (handle != brls::FONT_INVALID) {
            fallbacks.push_back(handle);
        }
    }
    // The shared font memory is the system's and stays mapped.
    if (!brls::Application::loadFontFromMemory(brls::FONT_CHINESE_SIMPLIFIED, standard.address,
                                               standard.size, false)) {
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

    // The Switch wrapper initializes set before main. Use only bundled locales
    // so users with other system languages get the complete English UI.
    const char* requested = std::getenv("O2N_UI_LANG");
#ifdef __SWITCH__
    u64 code = 0;
    char language[sizeof(code) + 1] = {};
    if (!requested && R_SUCCEEDED(setGetSystemLanguage(&code))) {
        std::memcpy(language, &code, sizeof(code));
        requested = language;
    }
#else
    if (!requested) requested = std::getenv("LC_ALL");
    if (!requested || !*requested) requested = std::getenv("LC_MESSAGES");
    if (!requested || !*requested) requested = std::getenv("LANG");
#endif
    const std::string_view locale = requested ? requested : "";
    const bool simplified = locale == "zh" || locale.substr(0, 7) == "zh-Hans" ||
                            locale.substr(0, 5) == "zh-CN" || locale.substr(0, 5) == "zh_CN" ||
                            locale.substr(0, 5) == "zh-SG" || locale.substr(0, 5) == "zh_SG";
    brls::Platform::APP_LOCALE_DEFAULT = simplified ? brls::LOCALE_ZH_HANS : brls::LOCALE_EN_US;
    if (!brls::Application::init()) {
        brls::Logger::error("borealis did not start");
        return EXIT_FAILURE;
    }
    brls::Application::createWindow("Ounce2NX settings");
#ifdef __SWITCH__
    useStandardFont();
#endif
    o2n::ui::applyStyle();
    brls::Application::getPlatform()->setThemeVariant(brls::ThemeVariant::DARK);
    brls::Application::setGlobalQuit(true); // + exits, as in other homebrew

    brls::Application::pushActivity(o2n::ui::mainActivity());
    o2n::ui::script::start();

    while (brls::Application::mainLoop()) {
    }
    return EXIT_SUCCESS;
}
