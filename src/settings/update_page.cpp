// Update Ounce2NX: this app's new versions, from the releases on GitHub
// (o2n/app_update.h). A fetched version takes the app's place as it starts
// again. By itself the app only looks for one when the player has turned that
// on, at each start, and asks before it fetches it.
#include <atomic>
#include <cstdio>
#include <memory>
#include <thread>

extern "C" {
#include "o2n/hbnro.h"
}
#include "games.hpp"
#include "kit.hpp"
#include "net.h"
#include "screens.hpp"

namespace o2n::ui
{
namespace
{
struct Job
{
    std::atomic<bool> cancel{false};
    std::atomic<uint64_t> done{0}, total{0};
    O2nNet net{};
    std::shared_ptr<O2nRelease> release; // found, or the one to fetch
    bool fetch = false; // look for the newest release, or fetch `release`
    // The UI thread's.
    bool quiet = false; // nobody asked for it: no dialog, no word of a failure
    brls::Dialog* dialog = nullptr;
    brls::Label *head = nullptr, *sizes = nullptr;
    ProgressBar* bar = nullptr;
};
using Jobbed = std::shared_ptr<Job>;

Jobbed g_job; // the one that runs
std::thread g_thread;
std::shared_ptr<O2nRelease> g_newer; // a release newer than this app
bool g_ask = false; // whether to fetch it, once nothing else is open
std::function<void()> g_changed;

void showNewer();
void begin(Jobbed j);

std::string iniPath()
{
    return root() + "/" O2N_APP_INI;
}

void changed()
{
    if (g_changed) {
        g_changed();
    }
}

void restart()
{
    o2n_ui_restart();
    brls::Application::quit();
}

void fetch()
{
    if (g_job || !g_newer) {
        return;
    }
    auto j = std::make_shared<Job>();
    j->fetch = true;
    j->release = g_newer;
    begin(j);
}

// Asks on the main screen: a page or a dialog that is open goes first.
void askWhenFree()
{
    if (!g_ask) {
        return;
    }
    if (brls::Application::getActivitiesStack().size() > 1) {
        brls::delay(300, askWhenFree);
        return;
    }
    g_ask = false;
    confirm(brls::getStr("o2n_settings/update/confirm", g_newer->version),
            brls::getStr("o2n_settings/update/channel"), brls::getStr("o2n_settings/update/action"),
            fetch);
}

// --- The thread ----------------------------------------------------------------

bool go(void* user, uint64_t done, uint64_t total)
{
    auto j = static_cast<Job*>(user);
    j->done = done;
    j->total = total;
    return !j->cancel;
}

// Resolve on the UI thread. Keep the shared network code independent of borealis.
void updateError(O2nUpEnd end)
{
    switch (end) {
    case O2N_UP_OFFLINE:
        return alert(brls::getStr("o2n_settings/update/offline"),
                     brls::getStr("o2n_settings/update/check_network"));
    case O2N_UP_UNSAFE:
        return alert(brls::getStr("o2n_settings/update/secure"),
                     brls::getStr("o2n_settings/update/check_date"));
    case O2N_UP_BUSY:
        return alert(brls::getStr("o2n_settings/update/busy"),
                     brls::getStr("o2n_settings/update/retry_hour"));
    case O2N_UP_ANSWER:
        return alert(brls::getStr("o2n_settings/update/answer"),
                     brls::getStr("o2n_settings/update/manual"));
    case O2N_UP_MEMORY:
        return alert(brls::getStr("o2n_settings/update/memory"),
                     brls::getStr("o2n_settings/files/retry"));
    case O2N_UP_CARD:
        return alert(brls::getStr("o2n_settings/update/write"),
                     brls::getStr("o2n_settings/game_tab/check_space"));
    case O2N_UP_DAMAGED:
        return alert(brls::getStr("o2n_settings/update/download_damaged"));
    default:
        return alert(brls::getStr("o2n_settings/system/link_lost"));
    }
}

void ended(Jobbed j, O2nUpEnd end)
{
    g_job = nullptr;
    if (!end && !j->fetch) {
        bool newer = o2n_version_cmp(j->release->version, O2N_UI_VERSION) > 0;
        g_newer = newer ? j->release : nullptr;
        if (newer && !j->dialog && !j->cancel && !g_ask) {
            g_ask = true;
            askWhenFree();
        }
    } else if (!end) {
        std::snprintf(appIni().updated_from, sizeof(appIni().updated_from), "%s", O2N_UI_VERSION);
        saveAppIni();
    }
    changed();
    if (!j->dialog) {
        return; // quiet, and nobody has asked since
    }
    brls::Dialog* d = j->dialog;
    j->dialog = nullptr;
    d->close([j, end] {
        if (end == O2N_UP_STOPPED) {
            toast(brls::getStr("o2n_settings/update/cancelled"));
        } else if (end) {
            updateError(end);
        } else if (j->fetch) {
            restart();
        } else if (g_newer) {
            showNewer();
        } else {
            alert(brls::getStr("o2n_settings/update/latest"),
                  brls::getStr("o2n_settings/update/channel"));
        }
    });
}

void work(Jobbed j)
{
    O2nUpEnd end = j->fetch ? o2n_app_fetch(&j->net, j->release.get(), o2n_ui_home())
                            : o2n_release_latest(&j->net, j->release.get());
    brls::sync([j, end] {
        if (g_thread.joinable()) {
            g_thread.join();
        }
        ended(j, end);
    });
}

void tick(Jobbed j)
{
    brls::delay(100, [j] {
        if (!j->dialog) {
            return;
        }
        uint64_t done = j->done, total = j->total;
        if (j->bar && total) {
            j->sizes->setText(brls::getStr("o2n_settings/system/size_progress", sizeText(done),
                                           sizeText(total)));
            j->bar->set((float)((double)done / (double)total));
        }
        tick(j);
    });
}

void openDialog(Jobbed j)
{
    auto box = column();
    j->head = text(j->fetch ? brls::getStr("o2n_settings/update/download", j->release->version)
                            : brls::getStr("o2n_settings/update/checking"),
                   24);
    j->head->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    box->addView(j->head);
    if (j->fetch) {
        j->bar = new ProgressBar();
        j->bar->setMarginTop(24);
        box->addView(j->bar);
        j->sizes = text(" ", 18, color::secondary());
        j->sizes->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        j->sizes->setMarginTop(16);
        box->addView(j->sizes);
    }
    j->dialog = workDialog(box, brls::getStr("o2n_settings/system/cancel"), [j] {
        if (!j->cancel) {
            j->cancel = true;
            o2n_ui_net_cancel();
            j->head->setText(brls::getStr("o2n_settings/system/stopping"));
        }
    });
    j->dialog->open();
    tick(j);
}

void begin(Jobbed j)
{
    o2n_ui_net(&j->net);
    j->net.go = go;
    j->net.user = j.get();
    if (!j->quiet) {
        openDialog(j);
    }
    try {
        g_job = j;
        g_thread = std::thread(work, j);
    } catch (...) {
        ended(j, O2N_UP_MEMORY);
    }
}

void look(bool quiet)
{
    if (g_job) {
        if (!quiet && !g_job->dialog) {
            openDialog(g_job); // the one that runs by itself: its end is shown
        }
        return;
    }
    auto j = std::make_shared<Job>();
    j->quiet = quiet;
    j->release = std::make_shared<O2nRelease>();
    begin(j);
}

// --- The page ------------------------------------------------------------------

class NewerPage : public Pane
{
  public:
    explicit NewerPage(std::shared_ptr<O2nRelease> r)
    {
        addResult(std::string("Ounce2NX ") + r->version, color::text(),
                  brls::getStr("o2n_settings/update/have", O2N_UI_VERSION));
        auto now = new Row(brls::getStr("o2n_settings/update/now"), Row::Kind::Action);
        now->setValue(sizeText(r->size));
        now->setHelp(brls::getStr("o2n_settings/update/restart"));
        now->onPress(fetch);
        add(now);
        add(looksItselfRow());
        const char* at = r->notes;
        std::string line(4096, 0);
        bool any = false;
        for (O2nNoteKind k;
             (k = o2n_release_note(&at, line.data(), line.size())) != O2N_NOTE_END;) {
            if (!any) {
                group(brls::getStr("o2n_settings/update/news"));
                any = true;
            }
            if (k == O2N_NOTE_HEADING) {
                group(line.c_str());
            } else {
                addParagraph(line.c_str(), k == O2N_NOTE_ITEM);
            }
        }
    }
};

void showNewer()
{
    g_ask = false;
    openPage(ROW_UPDATE(), new NewerPage(g_newer));
}
}

O2nAppIni& appIni()
{
    static O2nAppIni ini;
    static bool read = false;
    if (!read) {
        read = true;
        o2n_app_ini_read(iniPath().c_str(), &ini);
    }
    return ini;
}

bool saveAppIni()
{
    return o2n_app_ini_write(iniPath().c_str(), &appIni());
}

bool canUpdate()
{
    return !startedByTitle() && o2n_ui_can_restart();
}

void startUpdate()
{
    if (!canUpdate()) {
        return;
    }
    if (appIni().updated_from[0]) {
        if (o2n_version_cmp(O2N_UI_VERSION, appIni().updated_from) > 0) {
            auto done = brls::getStr("o2n_settings/update/done", O2N_UI_VERSION);
            if (oldTitles().empty()) {
                toast(done);
            } else {
                updateTitles(done + "\n");
            }
        }
        appIni().updated_from[0] = 0;
        saveAppIni();
    }
    if (appIni().auto_update) {
        look(true); // without a connection it ends without a word
    }
}

std::string updateState(bool& newer)
{
    newer = g_newer != nullptr;
    return newer ? brls::getStr("o2n_settings/game_tab/version_available", g_newer->version)
                 : brls::getStr("o2n_settings/files/version_name", O2N_UI_VERSION);
}

void onUpdateState(std::function<void()> changed)
{
    g_changed = std::move(changed);
}

void openUpdate()
{
    if (g_newer) {
        showNewer();
    } else {
        look(false);
    }
}

bool looksItself()
{
    return appIni().auto_update;
}

void setLooksItself(bool on)
{
    const bool previous = looksItself();
    if (on == previous) {
        return;
    }
    appIni().auto_update = on;
    if (!saveAppIni()) {
        appIni().auto_update = previous;
        alert(brls::getStr("o2n_settings/update/save_failed"),
              brls::getStr("o2n_settings/system/check_card"));
        return;
    }
    changed();
    if (on && !g_newer) {
        look(true);
    } else if (!on) {
        g_ask = false;
        if (g_job && g_job->quiet && !g_job->dialog) {
            g_job->cancel = true;
        }
    }
}

void refreshLooksItself(Row* row)
{
    const bool on = looksItself();
    row->setValue(on ? brls::getStr("o2n_settings/game_tab/on")
                     : brls::getStr("o2n_settings/game_tab/off"), on);
}

Row* looksItselfRow()
{
    auto r = new Row(ROW_LOOKS_ITSELF(), Row::Kind::Setting);
    r->setHelp(brls::getStr("o2n_settings/update/channel"));
    refreshLooksItself(r);
    r->onPress([r] {
        setLooksItself(!looksItself());
        refreshLooksItself(r);
    });
    return r;
}

void stopUpdate()
{
    if (g_job) {
        g_job->cancel = true;
        o2n_ui_net_cancel();
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
}
}
