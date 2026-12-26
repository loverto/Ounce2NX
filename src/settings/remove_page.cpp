// Remove files: a game's files on the SD card, by part. Uninstall game, or
// Remove all for a packed game, whose game stays in its installed title:
// all of them. What may go and in which order is o2n/remove.h; this file
// only draws it. The deletes run off the UI thread.
#include <atomic>
#include <cstring>
#include <deque>
#include <memory>

#include <borealis/core/i18n.hpp>

#include "games.hpp"
#include "kit.hpp"
#include "screens.hpp"

extern "C" {
#include "o2n/content.h"
#include "o2n/dlc.h"
#include "o2n/remove.h"
}

namespace o2n::ui
{
namespace
{
// A packed game: what an earlier install without the game's files left on
// the card. Everything those parts hold but modules/ and the warm list,
// which the runtime writes for a packed title too.
const uint32_t UNPACKED_PARTS = O2N_RM_BIT(O2N_RM_ROMFS) | O2N_RM_BIT(O2N_RM_OTHER) |
                                O2N_RM_BIT(O2N_RM_DLC) | O2N_RM_BIT(O2N_RM_CODE) |
                                O2N_RM_BIT(O2N_RM_PACK) | O2N_RM_BIT(O2N_RM_FIX) |
                                O2N_RM_BIT(O2N_RM_MOVIES);

// Takes modules/ and shaders-warm.txt of the game's folder out of a plan,
// each only when asked.
void keepRuntimeFiles(O2nRemovePlan& p, const std::string& dir, bool modules, bool warm)
{
    uint32_t n = 0;
    for (uint32_t k = 0; k < p.count; k++) {
        std::string path = p.t[k].path;
        if ((modules && path == dir + "/modules") || (warm && path == dir + "/shaders-warm.txt")) {
            continue;
        }
        p.t[n++] = p.t[k];
    }
    p.count = n;
}

std::string fileName(const std::string& path)
{
    size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

// Whether a plan holds this one file or folder of the game's, and nothing
// else.
bool only(const O2nRemovePlan& p, const char* name)
{
    for (uint32_t k = 0; k < p.count; k++) {
        if (fileName(p.t[k].path) != name) {
            return false;
        }
    }
    return p.count > 0;
}

// The file name of the game's title in install/, "" when not known.
std::string titleOf(const Game& g)
{
    if (!g.hasInfo) {
        return "";
    }
    char t[O2N_NAME_MAX];
    o2n_title_file_name(g.info->name, g.folder.c_str(), t, sizeof(t));
    return t;
}

// --- The deletes -------------------------------------------------------------

struct Job
{
    std::string folder, title;
    O2nRemovePlan plan;
    std::atomic<uint32_t> removed{0};
    std::atomic<bool> finished{false}; // set before the dialog closes
    bool ok = false;
    char err[O2N_PATH_MAX + 64] = "";
};

std::string fileCount(uint32_t n)
{
    return n == 1 ? brls::getStr("o2n_settings/files/file_one", n)
                  : brls::getStr("o2n_settings/files/file_many", n);
}

// The count, every 200 ms while the job runs (delays run on the UI thread,
// so the label is still there while `finished` is false).
void tick(std::shared_ptr<Job> job, brls::Label* count)
{
    brls::delay(200, [job, count] {
        if (job->finished) {
            return;
        }
        uint32_t n = job->removed;
        count->setText(fileCount(n));
        tick(job, count);
    });
}

// Runs the job with a dialog that counts the files, then `after` on the UI
// thread once the dialog has closed.
void runJob(std::shared_ptr<Job> job, std::function<void(Job&)> after)
{
    auto box = column();
    box->setAlignItems(brls::AlignItems::CENTER);
    box->addView(text(brls::getStr("o2n_settings/files/removing"), 24));
    auto count = text(fileCount(0), 18, color::secondary());
    count->setMarginTop(14);
    box->addView(count);
    auto d = workDialog(box, "", nullptr);
    // No input until the files are gone: a button could close the screens
    // under the dialog while the count still writes to it. Muted: borealis
    // plays its refusal sound each frame input is blocked.
    brls::Application::blockInputs(true);
    d->open();
    brls::async([job, d, after] {
        job->ok = o2n_remove_run(
                      root().c_str(), job->folder.c_str(), job->title.c_str(), &job->plan,
                      [](void* ctx, uint32_t n) {
                          auto j = static_cast<Job*>(ctx);
                          j->removed = n;
                      },
                      job.get(), job->err, sizeof(job->err)) == 0;
        job->finished = true;
        brls::sync([job, d, after] {
            brls::Application::unblockInputs();
            d->close([job, after] { after(*job); });
        });
    });
    tick(job, count);
}

// The job stopped at a file: its message is "<path>: <reason>".
void tellStopped(const Job& j)
{
    std::string err = j.err;
    size_t at = err.rfind(": ");
    alert(at == std::string::npos
              ? brls::getStr("o2n_settings/files/some_left")
              : brls::getStr("o2n_settings/files/file_failed", fileName(err.substr(0, at)),
                             err.substr(at + 2)),
          brls::getStr("o2n_settings/files/check_sd"));
}

// --- Remove files ------------------------------------------------------------

// One line of the page: a part, a parked version, a DLC, or a packed game's
// files from before it was packed.
struct Item
{
    enum Kind { Part, Version, Dlc, Unpacked } kind;
    uint64_t id; // the part (O2N_RM_*), the version's number or the DLC's ID
    std::string label;
    bool ticked = false;
};

std::string partLabel(unsigned part)
{
    switch (part) {
    case O2N_RM_ROMFS:
        return brls::getStr("o2n_settings/files/part_data");
    case O2N_RM_CODE:
        return brls::getStr("o2n_settings/files/part_code");
    case O2N_RM_PACK:
        return brls::getStr("o2n_settings/files/part_shader");
    case O2N_RM_FIX:
        return brls::getStr("o2n_settings/files/part_fix");
    case O2N_RM_MOVIES:
        return brls::getStr("o2n_settings/files/part_movies");
    case O2N_RM_LOGS:
        return brls::getStr("o2n_settings/files/part_logs");
    case O2N_RM_SETTINGS:
        return brls::getStr("o2n_settings/files/part_settings");
    case O2N_RM_TITLE:
        return brls::getStr("o2n_settings/files/part_title");
    default:
        return o2n_remove_title(part); // versions and DLC get individual labels below
    }
}

// What the line's title does not say. A packed game has its code, data and
// shader pack in its title: on the card they are what the runtime wrote
// (named for that), or from before.
std::string itemHelp(const Item& i, bool packed, bool runtimeFile)
{
    if (runtimeFile) {
        return brls::getStr("o2n_settings/files/runtime");
    }
    if (i.kind == Item::Unpacked) {
        return brls::getStr("o2n_settings/files/before_packed");
    }
    if (i.kind == Item::Version) {
        return brls::getStr("o2n_settings/files/not_in_use");
    }
    if (i.kind == Item::Dlc) {
        return "";
    }
    switch (i.id) {
    case O2N_RM_ROMFS:
    case O2N_RM_CODE:
    case O2N_RM_PACK:
        return packed ? brls::getStr("o2n_settings/files/before_packed")
                      : brls::getStr("o2n_settings/files/required");
    case O2N_RM_LOGS:
        return brls::getStr("o2n_settings/files/log_help");
    case O2N_RM_SETTINGS:
        return brls::getStr("o2n_settings/files/settings_help");
    case O2N_RM_TITLE:
        return brls::getStr("o2n_settings/files/title_help");
    }
    return "";
}

// A parked version as the Game version row names it: "Version 2.0.1a", else
// "Update 131072" or "Base game".
std::string versionName(const O2nContent& c, uint32_t number)
{
    O2nContentVersion v = {};
    v.update = number != 0;
    v.number = number;
    for (uint32_t k = 0; k < c.count; k++) {
        if (c.v[k].parked && c.v[k].number == number && c.v[k].update == (number != 0)) {
            v = c.v[k];
            break;
        }
    }
    if (v.name[0]) {
        return brls::getStr("o2n_settings/files/version_name", v.name);
    }
    return v.update ? brls::getStr("o2n_settings/files/update_number", v.number)
                    : brls::getStr("o2n_settings/files/base_game");
}

class RemovePage : public Pane
{
  public:
    explicit RemovePage(int index) : folder(games()[index].folder)
    {
        std::string why;
        if (!list(games()[index], why)) {
            addResult(brls::getStr("o2n_settings/files/read_failed"), color::bad(), why);
            return;
        }
        if (items.empty()) {
            addResult(brls::getStr("o2n_settings/files/nothing"), color::text());
            return;
        }
        group("");
        remove = new Row(brls::getStr("o2n_settings/files/remove"), Row::Kind::Danger);
        remove->onPress([this] { ask(); });
        add(remove);
        count();
    }

  private:
    std::string folder;
    std::deque<Item> items; // a deque: presses keep references
    Row* remove = nullptr;

    // The lines are what the card holds. A plan for each part: the shader
    // pack's list holds the fix pack too, and the fix pack still gets its
    // own line. False when the card cannot be read, and why.
    bool list(const Game& g, std::string& why)
    {
        static O2nRemovePlan plan;
        static O2nContent onCard;
        O2nRemoveItems all;
        char err[256];
        std::string title = titleOf(g);
        if (g.packed && o2n_remove_plan(root().c_str(), folder.c_str(), title.c_str(),
                                        UNPACKED_PARTS, &plan, err, sizeof(err)) == 0) {
            keepRuntimeFiles(plan, g.dir(), true, true);
            if (plan.count) {
                addItem({Item::Unpacked, 0, brls::getStr("o2n_settings/files/unpacked")}, true,
                        false);
            }
        }
        if (o2n_remove_items(root().c_str(), folder.c_str(), &all, err, sizeof(err)) != 0) {
            why = asSentence(err);
            return false;
        }
        if (o2n_content_read(root().c_str(), folder.c_str(), &onCard, err, sizeof(err)) != 0) {
            onCard = {};
        }
        for (unsigned part = 0; part < O2N_RM_PARTS; part++) {
            uint32_t n = part == O2N_RM_OTHER ? all.versions : part == O2N_RM_DLC ? all.dlcs : 1;
            for (uint32_t k = 0; k < n; k++) {
                O2nRemoveItems one = {};
                Item item = {Item::Part, part, partLabel(part)};
                if (part == O2N_RM_OTHER) {
                    uint32_t v = one.version[one.versions++] = all.version[k];
                    item = {Item::Version, v, versionName(onCard, v)};
                } else if (part == O2N_RM_DLC) {
                    uint64_t id = one.dlc[one.dlcs++] = all.dlc[k];
                    item = {Item::Dlc, id,
                            brls::getStr("o2n_settings/files/dlc", o2n_dlc_index(id))};
                } else if (all.versions && (part == O2N_RM_ROMFS || part == O2N_RM_CODE)) {
                    item.label = brls::getStr("o2n_settings/files/all_versions", item.label);
                }
                if (o2n_remove_plan_items(root().c_str(), folder.c_str(), title.c_str(),
                                          O2N_RM_BIT(part), &one, &plan, err, sizeof(err)) != 0) {
                    why = asSentence(err);
                    return false;
                }
                bool modules = part == O2N_RM_CODE && only(plan, "modules");
                bool warm = part == O2N_RM_PACK && only(plan, "shaders-warm.txt");
                if (modules || warm) {
                    item.label = modules ? brls::getStr("o2n_settings/files/saved_modules")
                                         : brls::getStr("o2n_settings/files/shader_warmup");
                }
                if (plan.count) {
                    addItem(item, g.packed, modules || warm);
                }
            }
        }
        return true;
    }

    void addItem(const Item& item, bool packed, bool runtimeFile)
    {
        items.push_back(item);
        Item& i = items.back();
        auto r = new Row(i.label, Row::Kind::Check);
        r->setHelp(itemHelp(i, packed, runtimeFile));
        r->onPress([this, r, &i] {
            i.ticked = !i.ticked;
            r->setTicked(i.ticked);
            count();
        });
        add(r);
    }

    void count()
    {
        int n = 0;
        for (const Item& i : items) {
            n += i.ticked;
        }
        remove->setValue(n ? brls::getStr("o2n_settings/files/selected", n) : "");
        remove->setLocked(n ? "" : brls::getStr("o2n_settings/files/choose"));
    }

    void ask()
    {
        // Each version and each DLC by name, even when every line is ticked:
        // the page lists O2N_RM_ITEM_MAX at most, and the card may hold more.
        // The dlc folder goes once it is empty.
        std::vector<std::string> names;
        uint32_t parts = 0;
        O2nRemoveItems some = {};
        bool unpacked = false;
        for (const Item& i : items) {
            if (!i.ticked) {
                continue;
            }
            names.push_back(i.label);
            if (i.kind == Item::Unpacked) {
                unpacked = true;
            } else if (i.kind == Item::Version) {
                parts |= O2N_RM_BIT(O2N_RM_OTHER);
                some.version[some.versions++] = (uint32_t)i.id;
            } else if (i.kind == Item::Dlc) {
                parts |= O2N_RM_BIT(O2N_RM_DLC);
                some.dlc[some.dlcs++] = i.id;
            } else {
                parts |= O2N_RM_BIT((unsigned)i.id);
            }
        }
        bool one = names.size() == 1;
        confirm(one ? brls::getStr("o2n_settings/files/remove_one", names[0])
                    : brls::getStr("o2n_settings/files/remove_many", names.size()),
                one ? "" : dialogList("", names), brls::getStr("o2n_settings/files/remove"),
                [folder = folder, parts, some, unpacked] {
                    removeParts(folder, parts, some, unpacked);
                },
                true);
    }

    // unpacked: what a packed game has from before it was packed too, every
    // version and DLC with it; modules/ and the warm list go only with their
    // own lines.
    static void removeParts(const std::string& folder, uint32_t parts, const O2nRemoveItems& some,
                            bool unpacked)
    {
        const Game& g = games()[gameIndex(folder)];
        auto job = std::make_shared<Job>();
        job->folder = folder;
        job->title = titleOf(g);
        static const O2nRemoveItems every = {};
        if (o2n_remove_plan_items(root().c_str(), folder.c_str(), job->title.c_str(),
                                  parts | (unpacked ? UNPACKED_PARTS : 0), unpacked ? &every : &some,
                                  &job->plan, job->err, sizeof(job->err)) != 0) {
            alert(brls::getStr("o2n_settings/files/remove_failed"), asSentence(job->err) + ".");
            return;
        }
        if (unpacked) {
            keepRuntimeFiles(job->plan, g.dir(), !(parts & O2N_RM_BIT(O2N_RM_CODE)),
                             !(parts & O2N_RM_BIT(O2N_RM_PACK)));
        }
        runJob(job, [job](Job&) {
            // Back to the game's screen, read again from the card.
            brls::Application::popActivity(brls::TransitionAnimation::FADE, [job] {
                reloadGame(job->folder, CATEGORY_FILES(), ROW_REMOVE_FILES());
                if (job->ok) {
                    toast(brls::getStr("o2n_settings/files/removed"));
                } else {
                    tellStopped(*job);
                }
            });
        });
    }
};
}

void openRemoveFiles(int index)
{
    openGamePage(index, ROW_REMOVE_FILES(), new RemovePage(index));
}

std::string uninstallTitle(const Game& game)
{
    return game.packed ? brls::getStr("o2n_settings/files/remove_all")
                       : brls::getStr("o2n_settings/files/uninstall_game");
}

void uninstallGame(int index)
{
    const Game& g = games()[index];
    auto job = std::make_shared<Job>();
    job->folder = g.folder;
    job->title = titleOf(g);
    if (o2n_remove_plan(root().c_str(), job->folder.c_str(), job->title.c_str(),
                        O2N_RM_BIT(O2N_RM_GAME), &job->plan, job->err, sizeof(job->err)) != 0) {
        alert(brls::getStr("o2n_settings/files/remove_failed"), asSentence(job->err) + ".");
        return;
    }
    // A packed game's title stays installed and puts its game.ini back at
    // its next start: the game itself goes only with Delete Software.
    bool packed = g.packed, installed = g.installed != 0;
    std::string row = uninstallTitle(g);
    auto run = [job, packed, installed, row] {
        runJob(job, [job, packed, installed, row](Job&) {
            reloadGame(job->folder, CATEGORY_FILES(), row);
            if (!job->ok) {
                tellStopped(*job);
            } else if (packed) {
                alert(brls::getStr("o2n_settings/files/all_removed"),
                      brls::getStr("o2n_settings/files/game_stays"));
            } else if (installed) {
                alert(brls::getStr("o2n_settings/files/uninstalled"),
                      brls::getStr("o2n_settings/files/icon_stays"));
            } else {
                toast(brls::getStr("o2n_settings/files/uninstalled"));
            }
        });
    };
    if (packed) {
        confirm(localizedQuestion(brls::internal::getRawStr("o2n_settings/files/remove_all_confirm"),
                                  g.displayName()),
                brls::getStr("o2n_settings/files/remove_all_detail"),
                brls::getStr("o2n_settings/files/remove_all"), run, true);
    } else {
        confirm(localizedQuestion(brls::internal::getRawStr("o2n_settings/files/uninstall_confirm"),
                                  g.displayName()),
                brls::getStr("o2n_settings/files/uninstall_detail"),
                brls::getStr("o2n_settings/files/uninstall"), run, true);
    }
}
}
