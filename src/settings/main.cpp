// Ounce2NX settings app (homebrew NRO). Lists the games under
// sdmc:/switch/ounce2nx/games and edits each one's settings.ini. It does not
// start games: every game is its own installed title on the home screen. A
// packed title opens it for its own game ("--title <folder>") and starts
// the game when it closes.
#include <borealis.hpp>

#include <cstdlib>
#include <cstring>
#include <string_view>

#include "games.hpp"
#include "kit.hpp"
#include "locale.hpp"
#include "screens.hpp"
#include "script.hpp"

#ifdef __SWITCH__
#include <switch.h>

#include "o2n/one_nro.h"

#include <vector>

namespace
{
// Use the requested system face first, including the right Han glyphs.
// Keep the other fonts and controller icons available as fallbacks.
void useSystemFont(std::string_view locale)
{
    if (locale == "zh-Hans") {
        return; // Already the primary face in borealis.
    }
    auto type = locale == "zh-Hant" ? PlSharedFontType_ChineseTraditional
              : locale == "ko"      ? PlSharedFontType_KO
                                    : PlSharedFontType_Standard;
    PlFontData primary;
    if (R_FAILED(plGetSharedFontByType(&primary, type))) {
        return;
    }
    std::vector<int> fallbacks;
    for (const std::string& name :
         {brls::FONT_REGULAR, brls::FONT_CHINESE_SIMPLIFIED, brls::FONT_CHINESE_SIMPLIFIED_EXT,
          brls::FONT_CHINESE_TRADITIONAL, brls::FONT_KOREAN_REGULAR, brls::FONT_SWITCH_ICONS,
          brls::FONT_MATERIAL_ICONS}) {
        int handle = brls::Application::getFont(name);
        if (handle != brls::FONT_INVALID) {
            fallbacks.push_back(handle);
        }
    }
    // The shared font memory is the system's and stays mapped.
    if (!brls::Application::loadFontFromMemory(brls::FONT_CHINESE_SIMPLIFIED, primary.address,
                                               primary.size, false)) {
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
    o2n::ui::setStart(argc, argv);
#ifdef __SWITCH__
    // The app's own file has to be closed for this: borealis opened its RomFS
    // before main (userAppInit). A packed title has done this already, and
    // there is no loader to hand over to.
    if (!o2n::ui::startedByTitle() && argc > 0 && envHasNextLoad()) {
        const char* home = "sdmc:/switch/ounce2nx/Ounce2NX.nro";
        romfsExit();
        bool replaced = o2n_one_nro_update(home); // a new version it fetched
        replaced = o2n_one_nro(home, argv[0]) || replaced;
        if (o2n_one_nro_hand_over(home, argv[0], replaced)) {
            envSetNextLoad(home, home);
            return EXIT_SUCCESS;
        }
        romfsInit();
    }
#endif
    // Use the system language, independently of the game's language setting.
#ifdef __SWITCH__
    u64 code = 0;
    char requested[sizeof(code) + 1] = {};
    if (R_SUCCEEDED(setGetSystemLanguage(&code))) {
        std::memcpy(requested, &code, sizeof(code));
    }
    const auto locale = o2n::ui::settingsLocale(requested);
#else
    const char* requested = std::getenv("O2N_UI_LANG");
    if (!requested || !*requested) requested = std::getenv("LC_ALL");
    if (!requested || !*requested) requested = std::getenv("LC_MESSAGES");
    if (!requested || !*requested) requested = std::getenv("LANG");
    const auto locale = o2n::ui::settingsLocale(requested ? requested : "");
#endif
    brls::Platform::APP_LOCALE_DEFAULT = o2n::ui::resourceLocale(locale, o2n::ui::startedByTitle());
    if (!brls::Application::init()) {
        brls::Logger::error("borealis did not start");
        return EXIT_FAILURE;
    }
    // readGame also produces the visible problem descriptions.
    o2n::ui::loadGames();
    brls::Application::createWindow("Ounce2NX settings");
#ifdef __SWITCH__
    useSystemFont(locale);
#endif
    o2n::ui::applyStyle();
    brls::Application::getPlatform()->setThemeVariant(brls::ThemeVariant::DARK);
    brls::Application::setGlobalQuit(true); // + exits, as in other homebrew
    // Every way out (+, B at the top, HOME) fires this before the screens
    // go: a file check or an install still running stops, and its thread
    // ends first.
    brls::Application::getExitEvent()->subscribe([] {
        o2n::ui::stopFileCheck();
        o2n::ui::stopInstall();
        o2n::ui::stopTransfer();
        o2n::ui::stopUpdate();
        o2n::ui::stopTitleUpdate();
    });

    o2n::ui::openFirstScreen();
    o2n::ui::startUpdate();
    o2n::ui::script::start();

    while (brls::Application::mainLoop()) {
    }
    o2n::ui::stopFileCheck();
    o2n::ui::stopInstall();
    o2n::ui::stopTransfer();
    o2n::ui::stopUpdate();
    o2n::ui::stopTitleUpdate();
    return EXIT_SUCCESS;
}
