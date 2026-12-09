// The System tab: the last run, what is running (and ending it), and the
// HOME menu's icon cache. Also the About tab and the tab shown without games.
#include <cstdio>
#include <string_view>

#include "games.hpp"
#include "kit.hpp"
#include <borealis/core/i18n.hpp>
#include "screens.hpp"

namespace o2n::ui
{
namespace
{
std::string code(uint32_t rc)
{
    char t[16];
    std::snprintf(t, sizeof(t), "0x%x", rc);
    return t;
}

std::string runStatus(std::string_view summary)
{
    auto begins = [&](std::string_view prefix) { return summary.substr(0, prefix.size()) == prefix; };
    if (begins("Boot failed:")) return brls::getStr("o2n_settings/console_tab/run_boot_failed");
    if (begins("Game ran and stopped:")) return brls::getStr("o2n_settings/console_tab/run_stopped");
    if (begins("Game entered but")) return brls::getStr("o2n_settings/console_tab/run_incomplete");
    if (begins("Could not start the game thread")) return brls::getStr("o2n_settings/console_tab/run_thread_failed");
    if (begins("The Ounce2NX runtime itself crashed")) return brls::getStr("o2n_settings/console_tab/run_crashed");
    if (begins("Self-test passed") || begins("Map test passed"))
        return brls::getStr("o2n_settings/console_tab/run_test_passed");
    if (begins("Self-test failed") || begins("Stopped in the "))
        return brls::getStr("o2n_settings/console_tab/run_test_failed");
    if (begins("Lazy memory ready"))
        return brls::getStr("o2n_settings/console_tab/run_memory_ready");
    return brls::getStr("o2n_settings/console_tab/run_report");
}

class ConsoleTab : public Page
{
  public:
    ConsoleTab()
    {
        content->addView(section(brls::getStr("o2n_settings/console_tab/last_run")));
        content->addView(lastRun());
        content->addView(section(brls::getStr("o2n_settings/console_tab/running_now")));
        appCard = card();
        content->addView(appCard);
        buildApp();
        fillApp();
        content->addView(section(brls::getStr("o2n_settings/console_tab/home_icons")));
        content->addView(icons());
        content->addView(section(brls::getStr("o2n_settings/console_tab/logs")));
        content->addView(logs());
    }

  private:
    brls::Box* appCard;

    brls::Label* lastLine;
    brls::Label* lastLog;

    brls::View* lastRun()
    {
        auto c = card();
        lastLine = text("", 19);
        lastLine->setIsWrapping(true);
        c->addView(lastLine);
        lastLog = note("", 16);
        lastLog->setMarginTop(4);
        c->addView(lastLog);
        showLastRun();
        return c;
    }

    // Read again after Delete logs.
    void showLastRun()
    {
        std::string s, dir, game;
        if (!o2n::ui::lastRun(s, dir, game) || s.empty()) {
            lastLine->setText(brls::getStr("o2n_settings/console_tab/never_run"));
            lastLog->setVisibility(brls::Visibility::GONE);
            return;
        }
        const auto status = runStatus(s);
        lastLine->setText(game.empty() ? status : game + ": " + status);
        lastLog->setText(brls::getStr("o2n_settings/console_tab/log_path") + dir + "/last.log");
        lastLog->setVisibility(brls::Visibility::VISIBLE);
    }

    brls::View* logs()
    {
        auto c = card();
        c->addView(note(brls::getStr("o2n_settings/console_tab/logs_hint"), 17));
        auto buttons = row();
        buttons->setMarginTop(14);
        auto b = button(brls::getStr("o2n_settings/console_tab/delete_logs"), ButtonKind::Danger, [this] {
            confirm(brls::getStr("o2n_settings/console_tab/delete_all_logs"), brls::getStr("o2n_settings/console_tab/delete"), [this] {
                int left = deleteLogs();
                showLastRun();
                if (left) {
                    alert(brls::getStr("o2n_settings/console_tab/delete_failed"),
                          brls::getStr("o2n_settings/console_tab/undeleted", left));
                } else {
                    toast(brls::getStr("o2n_settings/console_tab/deleted"));
                }
            }, true);
        });
        b->setWidth(304);
        buttons->addView(b);
        c->addView(buttons);
        return c;
    }

    // The card's views are made once and updated in place: a dialog gives
    // focus back to the button that opened it, so none may be deleted.
    brls::Label* appLine = nullptr;
    brls::Label* appSub = nullptr;
    brls::Button* appEnd = nullptr;
    brls::Button* appRefresh = nullptr;

    void buildApp()
    {
        appLine = text("", 20);
        appCard->addView(appLine);
        appSub = note("", 16);
        appSub->setMarginTop(4);
        appCard->addView(appSub);
        auto buttons = row();
        buttons->setMarginTop(16);
        appEnd = button(brls::getStr("o2n_settings/console_tab/end_game"), ButtonKind::Danger, [this] { endGame(); });
        appEnd->setWidth(304);
        appEnd->setMarginRight(16);
        buttons->addView(appEnd);
        appRefresh = button(brls::getStr("o2n_settings/console_tab/refresh"), ButtonKind::Plain, [this] {
            refreshApp();
            fillApp();
        });
        appRefresh->setWidth(304);
        buttons->addView(appRefresh);
        appCard->addView(buttons);
    }

    void fillApp()
    {
        const O2nUiApp& a = runningApp();
        int g = runningGame();
        if (!a.pid) {
            appLine->setText(brls::getStr("o2n_settings/console_tab/nothing"));
            appSub->setText(brls::getStr("o2n_settings/console_tab/no_open"));
        } else if (a.self) {
            appLine->setText(brls::getStr("o2n_settings/console_tab/this_app"));
            appSub->setText(brls::getStr("o2n_settings/console_tab/in_place", hex16(a.tid)));
        } else if (g >= 0) {
            appLine->setText(games()[g].displayName());
            appSub->setText(brls::getStr("o2n_settings/console_tab/restart_apply"));
        } else {
            appLine->setText(brls::getStr("o2n_settings/console_tab/other_app"));
            appSub->setText(brls::getStr("o2n_settings/console_tab/not_ours", hex16(a.tid)));
        }
        bool canEnd = g >= 0;
        if (!canEnd && brls::Application::getCurrentFocus() == appEnd) {
            brls::Application::giveFocus(appRefresh);
        }
        appEnd->setVisibility(canEnd ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    }

    void endGame()
    {
        int g = runningGame();
        if (g < 0) {
            return;
        }
        confirm(brls::getStr("o2n_settings/console_tab/end_confirm", games()[g].displayName()), brls::getStr("o2n_settings/console_tab/end_game"),
                [this] {
                    uint32_t rc = o2n_ui_end_app(runningApp().pid);
                    refreshApp();
                    if (rc) {
                        alert(brls::getStr("o2n_settings/console_tab/end_failed"), brls::getStr("o2n_settings/console_tab/service_error", "pm:shell", code(rc)));
                    } else {
                        toast(brls::getStr("o2n_settings/console_tab/ended"));
                    }
                    fillApp();
                },
                true);
    }

    brls::View* icons()
    {
        auto c = card();
        c->addView(note(brls::getStr("o2n_settings/console_tab/icons_hint"),
                        17));
        auto buttons = row();
        buttons->setMarginTop(14);
        auto b = button(brls::getStr("o2n_settings/console_tab/check_icons"), ButtonKind::Plain, [] { checkIcons(); });
        b->setWidth(304);
        buttons->addView(b);
        c->addView(buttons);
        return c;
    }

    static void checkIcons()
    {
        std::string report;
        for (Game& g : games()) {
            if (!g.hasInfo) {
                continue;
            }
            O2nUiIcon ic;
            uint32_t rc = o2n_ui_icon_compare(g.info->title_id, &ic);
            report += g.displayName() + ": ";
            if (rc) {
                report += brls::getStr("o2n_settings/console_tab/icon_check_failed", code(rc));
            } else if (!ic.cache_bytes || !ic.storage_bytes) {
                report += brls::getStr("o2n_settings/console_tab/missing_icon");
            } else {
                report += ic.same ? brls::getStr("o2n_settings/console_tab/up_to_date") : brls::getStr("o2n_settings/console_tab/old_icon");
            }
            report += "\n";
        }
        if (report.empty()) {
            report = brls::getStr("o2n_settings/console_tab/no_installed");
        }
        confirm(report + brls::getStr("o2n_settings/console_tab/empty_icons_confirm"),
                brls::getStr("o2n_settings/console_tab/empty_cache"), [] {
                    uint32_t rc = o2n_ui_icon_cache_clear();
                    if (rc) {
                        alert(brls::getStr("o2n_settings/console_tab/empty_failed"), brls::getStr("o2n_settings/console_tab/service_error", "ns", code(rc)));
                    } else {
                        alert(brls::getStr("o2n_settings/console_tab/emptied"), brls::getStr("o2n_settings/console_tab/restart_icons"));
                    }
                });
    }
};

class AboutTab : public Page
{
  public:
    AboutTab()
    {
        auto c = card();
        c->addView(text("Ounce2NX " O2N_UI_VERSION, 28));
        auto n = note(brls::getStr("o2n_settings/console_tab/about_intro"),
                      18);
        n->setMarginTop(4);
        c->addView(n);
        content->addView(c);
        content->addView(section(brls::getStr("o2n_settings/console_tab/files")));
        auto f = card();
        f->addView(note(brls::getStr("o2n_settings/console_tab/files_hint", root()),
                        17));
        content->addView(f);
        content->addView(section(brls::getStr("o2n_settings/console_tab/open_source")));
        auto l = card();
        l->addView(note(std::string("Ounce2NX: MIT\nborealis: Apache 2.0\n"
                                    "nanovg: zlib; yoga: MIT; fmt: MIT; tinyxml2: zlib; "
                                    "tweeny: MIT; libpulsar: MIT\n"
                                    "Material Icons: Apache 2.0\nlibnx: ISC\ndeko3d: zlib\n") +
                        brls::getStr("o2n_settings/console_tab/license_location"), 17));
        content->addView(l);
    }
};

class NoGamesTab : public Page
{
  public:
    NoGamesTab()
    {
        auto c = card();
        c->addView(text(brls::getStr("o2n_settings/console_tab/no_games"), 26));
        auto n = note(brls::getStr("o2n_settings/console_tab/no_games_hint", root() + "/games"),
                      18);
        n->setMarginTop(4);
        c->addView(n);
        content->addView(c);
    }
};
}

brls::View* makeConsoleTab()
{
    return new ConsoleTab();
}

brls::View* makeAboutTab()
{
    return new AboutTab();
}

brls::View* makeNoGamesTab()
{
    return new NoGamesTab();
}

namespace
{
brls::TabFrame* g_tabs = nullptr;

void fillTabs(brls::TabFrame* tabs)
{
    if (games().empty()) {
        tabs->addTab(brls::getStr("o2n_settings/console_tab/games"), [] { return makeNoGamesTab(); });
    }
    for (size_t k = 0; k < games().size(); k++) {
        tabs->addTab(games()[k].displayName(), [k] { return makeGameTab((int)k); });
    }
    tabs->addSeparator();
    tabs->addTab(brls::getStr("o2n_settings/console_tab/system"), [] { return makeConsoleTab(); });
    tabs->addTab(brls::getStr("o2n_settings/console_tab/about"), [] { return makeAboutTab(); });
}
}

void reloadTabs(int focus)
{
    loadGames();
    refreshApp();
    g_tabs->clearTabs();
    fillTabs(g_tabs);
    int last = games().empty() ? 0 : (int)games().size() - 1;
    g_tabs->focusTab(focus < 0 ? 0 : focus > last ? last : focus);
}

brls::Activity* mainActivity()
{
    auto tabs = new brls::TabFrame();
    g_tabs = tabs;
    fillTabs(tabs);
    tabs->getAppletFrameItem()->title = "Ounce2NX";
    tabs->getAppletFrameItem()->setIconFromRes("img/o2n_icon.png");
    auto frame = new brls::AppletFrame(tabs);
    return new brls::Activity(frame);
}
}
