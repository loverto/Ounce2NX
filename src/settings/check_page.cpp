// Check files: a game's files against the lists of its last copy from the
// PC, and the checks that need no list (o2n/filecheck.h). The check runs on
// a thread of its own under a dialog with its progress and Cancel; the
// result opens as a page. Every exit of the app (+, B at the top, HOME)
// goes through borealis's exit event first: stopFileCheck there stops the
// thread and waits for it, so no check outlives the app. Inside a packed
// title that matters most: the title starts again right after the app.
#include <atomic>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <thread>
#include <vector>

#include <borealis/core/i18n.hpp>

#include "games.hpp"
#include "kit.hpp"
#include "screens.hpp"

extern "C" {
#include "o2n/filecheck.h"
}

namespace o2n::ui
{
namespace
{
struct CheckJob
{
    // Set before the thread starts, read by it.
    std::string files, card, titlePacked;
    O2nFilesCheck in{};
    std::unique_ptr<O2nFilesResult> result;
    // The thread's answer, read once it finished.
    int rc = 0;
    char err[160] = "";
    // Shared while it runs.
    std::atomic<bool> cancel{false};
    std::atomic<bool> finished{false};
    std::atomic<uint64_t> done{0}, total{0};
    // The check's own thread's: the file it reads.
    std::string path;
    // The UI thread's.
    std::string folder;
    bool packed = false;
    bool own = false;     // the app runs inside this packed game's title
    bool mounted = false; // the title's files are open
    uint32_t mountRc = 0;
    brls::Dialog* dialog = nullptr;
    brls::Label *head = nullptr, *sizes = nullptr;
    ProgressBar* bar = nullptr;
};

std::shared_ptr<CheckJob> g_job;
std::thread g_thread;

std::string byteCount(uint64_t n)
{
    return n == 1 ? brls::getStr("o2n_settings/files/byte", n)
                  : brls::getStr("o2n_settings/files/bytes", n);
}

bool progress(void* ctx, uint64_t done, uint64_t total, const char* path)
{
    auto j = static_cast<CheckJob*>(ctx);
    j->done = done;
    j->total = total;
    if (j->path != path) {
        j->path = path;
        if (path[0]) {
            o2n_ui_check_pause();
        }
    }
    return !j->cancel;
}

void closeTitle(CheckJob& j)
{
    if (j.mounted) {
        o2n_ui_title_unmount();
        j.mounted = false;
    }
}

void showResult(std::shared_ptr<CheckJob> j);

// On the UI thread, once the thread posted its end.
void finish(std::shared_ptr<CheckJob> j)
{
    if (j == g_job && g_thread.joinable()) {
        g_thread.join(); // it has returned or is about to
    }
    closeTitle(*j);
    brls::Dialog* d = j->dialog;
    j->dialog = nullptr;
    d->close([j] {
        if (j->rc != 0) {
            alert(brls::getStr("o2n_settings/files/check_failed"), asSentence(j->err) + ".");
        } else if (j->result->cancelled) {
            toast(brls::getStr("o2n_settings/files/check_stopped"));
        } else {
            showResult(j);
        }
    });
}

void work(std::shared_ptr<CheckJob> j)
{
    j->rc = o2n_files_check(&j->in, j->result.get(), j->err, sizeof(j->err));
    j->finished = true;
    brls::sync([j] { finish(j); });
}

// The progress, every 200 ms while the check runs (delays run on the UI
// thread: the dialog is still open while `finished` is false).
void tick(std::shared_ptr<CheckJob> j)
{
    brls::delay(200, [j] {
        if (j->finished || !j->dialog) {
            return;
        }
        uint64_t done = j->done, total = j->total;
        if (total) {
            j->sizes->setText(brls::getStr("o2n_settings/files/progress", sizeText(done),
                                           sizeText(total)));
            j->bar->set((float)((double)done / (double)total));
        }
        tick(j);
    });
}

// Only asks the check to stop: the dialog closes when the thread has ended,
// never under it.
void stop(std::shared_ptr<CheckJob> j)
{
    if (!j->cancel) {
        j->cancel = true;
        j->head->setText(brls::getStr("o2n_settings/files/stopping"));
    }
}

void openProgress(std::shared_ptr<CheckJob> j)
{
    auto box = column();
    j->head = text(brls::getStr("o2n_settings/files/checking"), 24);
    j->head->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    box->addView(j->head);
    j->bar = new ProgressBar();
    j->bar->setMarginTop(24);
    box->addView(j->bar);
    j->sizes = text(" ", 18, color::secondary());
    j->sizes->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    j->sizes->setMarginTop(16);
    box->addView(j->sizes);
    j->dialog = workDialog(box, brls::getStr("o2n_settings/files/cancel"), [j] { stop(j); });
    j->dialog->open();
}

// --- The result ----------------------------------------------------------------

std::string what(const O2nFilesProblem& p)
{
    switch (p.kind) {
    case O2N_FILES_MISSING:
        return brls::getStr("o2n_settings/files/missing");
    case O2N_FILES_SIZE:
    case O2N_FILES_DIFFERS:
        return brls::getStr("o2n_settings/files/damaged"); // not what the copy sent
    case O2N_FILES_BAD:
    case O2N_FILES_LIST_BAD:
        return brls::getStr("o2n_settings/files/invalid"); // fails a check of its own content
    case O2N_FILES_UNREADABLE:
        return brls::getStr("o2n_settings/files/unreadable");
    case O2N_FILES_NOT_CHECKED:
        return brls::getStr("o2n_settings/files/not_checked");
    }
    return "";
}

// More about a problem, where that says something its name does not.
std::string details(const O2nFilesProblem& p)
{
    if (p.kind == O2N_FILES_NOT_CHECKED) {
        return brls::getStr("o2n_settings/files/no_memory");
    }
    if (p.kind != O2N_FILES_SIZE) {
        return asSentence(p.why);
    }
    std::string is = sizeText(p.size), was = sizeText(p.expect);
    if (is == was) {
        is = byteCount(p.size);
        was = byteCount(p.expect);
    }
    return brls::getStr("o2n_settings/files/size_mismatch", is, was);
}

// A path from the game's folder on one line: folders at its start give way
// to the file's name.
std::string fitPath(const std::string& path, float size, float width)
{
    std::string shown = path;
    for (size_t at = 0; fit(shown, size, width) != shown;) {
        at = path.find('/', at);
        if (at == std::string::npos) {
            return fit(shown, size, width);
        }
        shown = "\u2026" + path.substr(at++);
    }
    return shown;
}

class ResultPage : public Pane
{
  public:
    explicit ResultPage(std::shared_ptr<CheckJob> job) : j(job)
    {
        const O2nFilesResult& r = *j->result;
        uint32_t found = r.count + r.more;
        // A packed game whose title's files were not opened: its card files only.
        bool cardOnly = j->packed && j->files.empty();
        // Every file could be compared with a list.
        bool all = r.units && r.listed_units == r.units && !r.unlisted;
        bool closed = cardOnly && j->own;
        std::string partly = closed     ? brls::getStr("o2n_settings/files/open_failed", j->mountRc)
                             : cardOnly ? brls::getStr("o2n_settings/files/card_only")
                             : !all     ? brls::getStr("o2n_settings/files/partial")
                                        : "";
        if (!found) {
            addResult(brls::getStr("o2n_settings/files/no_problems"),
                      all || cardOnly ? color::good() : color::text(),
                      closed     ? partly
                      : cardOnly ? brls::getStr("o2n_settings/files/check_title", partly)
                      : !all     ? brls::getStr("o2n_settings/files/check_all", partly)
                      : r.files_hashed == 1
                          ? brls::getStr("o2n_settings/files/checked_one", r.files_hashed,
                                         sizeText(r.bytes_read))
                          : brls::getStr("o2n_settings/files/checked_many", r.files_hashed,
                                         sizeText(r.bytes_read)));
            return;
        }
        // Not damaged as the list has it, so Remove damaged files leaves them,
        // but a copy may pass over them too: their size can be right.
        uint32_t inTitle = 0, kept = 0;
        std::vector<std::string> damaged;
        for (uint32_t k = 0; k < r.count; k++) {
            const O2nFilesProblem& p = r.problem[k];
            inTitle += p.title;
            kept += !p.title && (p.kind == O2N_FILES_BAD || p.kind == O2N_FILES_UNREADABLE);
            if (!p.title && o2n_files_damaged(&p)) {
                damaged.push_back(p.path);
            }
        }
        addResult(found == 1 ? brls::getStr("o2n_settings/files/found_one", found)
                             : brls::getStr("o2n_settings/files/found_many", found),
                  color::bad(),
                  j->packed ? packedAdvice(inTitle)
                  : damaged.empty() ? brls::getStr("o2n_settings/files/copy_again")
                                    : brls::getStr("o2n_settings/files/remove_then_copy"));
        bool both = inTitle && inTitle < r.count;
        for (bool title : {true, false}) {
            if (both) {
                group(title ? brls::getStr("o2n_settings/files/in_title")
                            : brls::getStr("o2n_settings/files/on_sd"));
            }
            addProblems(title);
        }
        if (found > listed) {
            addText(brls::getStr("o2n_settings/files/more", found - listed));
        }
        if (!j->packed && kept) {
            addText(brls::getStr("o2n_settings/files/retry_part", ROW_REMOVE_FILES()));
        }
        if (!partly.empty()) {
            addText(partly);
        }
        // A copy keeps a file of the right size: a damaged one goes first.
        if (!j->packed && !damaged.empty()) {
            group("");
            auto b = new Row(brls::getStr("o2n_settings/files/remove_damaged"), Row::Kind::Danger);
            b->onPress([this, damaged] {
                auto job = j;
                auto n = damaged.size();
                confirm(n == 1 ? brls::getStr("o2n_settings/files/remove_damaged_one", n)
                               : brls::getStr("o2n_settings/files/remove_damaged_many", n),
                        dialogList("", damaged), brls::getStr("o2n_settings/files/remove"),
                        [job] { removeDamaged(job); }, true);
            });
            add(b);
        }
    }

  private:
    // More than this is nothing to page through: what to do comes after it.
    static constexpr uint32_t SHOWN = 30;

    std::shared_ptr<CheckJob> j;
    uint32_t listed = 0;

    void addProblems(bool inTitle)
    {
        const O2nFilesResult& r = *j->result;
        for (uint32_t k = 0; k < r.count && listed < SHOWN; k++) {
            const O2nFilesProblem& p = r.problem[k];
            if (p.title != inTitle) {
                continue;
            }
            auto row = new Row(fitPath(p.path, 20, 960), Row::Kind::Setting);
            row->setValue(what(p));
            row->setHelp(details(p));
            add(row);
            listed++;
        }
    }

    // A packed game's data is in its title, which only an installation
    // changes. The title puts game.ini and packed.ini on the card when either
    // is missing or packed.ini is another pack's; a game.ini there that does
    // not load stays.
    std::string packedAdvice(uint32_t inTitle)
    {
        const O2nFilesResult& r = *j->result;
        bool iniBad = false, packedOk = true;
        for (uint32_t k = 0; k < r.count; k++) {
            const O2nFilesProblem& p = r.problem[k];
            if (!p.title) {
                iniBad |= std::string(p.path) == "game.ini" && p.kind == O2N_FILES_BAD;
                packedOk &= std::string(p.path) != "packed.ini";
            }
        }
        bool reset = iniBad && packedOk;
        if (inTitle == r.count) {
            return brls::getStr("o2n_settings/files/reinstall");
        }
        if (inTitle || r.more) {
            return reset ? brls::getStr("o2n_settings/files/reinstall_remove_start",
                                        brls::getStr("o2n_settings/files/remove_all"))
                         : brls::getStr("o2n_settings/files/reinstall_start");
        }
        return reset ? brls::getStr("o2n_settings/files/remove_start",
                                    brls::getStr("o2n_settings/files/remove_all"))
                     : brls::getStr("o2n_settings/files/start_once");
    }

    static void removeDamaged(std::shared_ptr<CheckJob> j)
    {
        uint32_t removed = 0;
        char err[200] = "";
        bool ok = o2n_files_remove_damaged(j->files.c_str(), j->result.get(), &removed, err,
                                           sizeof(err)) == 0;
        // Back to the game's screen: what this one showed is out of date. On
        // the next frame: this runs while the question's dialog is still
        // being closed.
        brls::sync([ok, removed, folder = j->folder] {
            brls::Application::popActivity(brls::TransitionAnimation::FADE, [ok, removed, folder] {
                reloadGame(folder, CATEGORY_FILES(), ROW_CHECK_FILES()); // what is missing now
                if (ok) {
                    alert(removed == 1 ? brls::getStr("o2n_settings/files/removed_one", removed)
                                       : brls::getStr("o2n_settings/files/removed_many", removed),
                          brls::getStr("o2n_settings/files/copy_again"));
                } else {
                    alert(brls::getStr("o2n_settings/files/damage_remove_failed"),
                          brls::getStr("o2n_settings/files/recheck"));
                }
            });
        });
    }
};

void showResult(std::shared_ptr<CheckJob> j)
{
    openGamePage(gameIndex(j->folder), ROW_CHECK_FILES(), new ResultPage(j));
}
}

void startCheck(int index)
{
    if (g_job && !g_job->finished) {
        return; // one at a time
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
    Game& g = games()[index];
    auto j = std::make_shared<CheckJob>();
    j->folder = g.folder;
    j->packed = g.packed;
    j->result.reset(new (std::nothrow) O2nFilesResult);
    if (!j->result) {
        alert(brls::getStr("o2n_settings/files/check_no_memory"),
              brls::getStr("o2n_settings/files/retry"));
        return;
    }
    if (g.packed) {
        // A packed game's own files can be opened only from inside its
        // title; elsewhere only its files on the card are checked.
        j->card = g.dir();
        j->own = startedByTitle() && titleGame() == index;
        if (j->own) {
            char root[512] = ""; // the desktop build's stand-in folder can be long
            j->mountRc = o2n_ui_title_mount(g.hasInfo ? g.info->title_id : 0, true, root,
                                            sizeof(root));
            if (j->mountRc == 0) {
                j->mounted = true;
                j->files = std::string(root) + "/game";
                j->titlePacked = std::string(root) + "/" + "packed.ini";
            } else {
                brls::Logger::error("file check: the title's files did not open (0x{:x})",
                                    j->mountRc);
            }
        }
    } else {
        j->files = g.dir();
    }
    j->in.files = j->files.empty() ? nullptr : j->files.c_str();
    j->in.card = j->card.empty() ? nullptr : j->card.c_str();
    j->in.title_packed = j->titlePacked.empty() ? nullptr : j->titlePacked.c_str();
    j->in.progress = progress;
    j->in.ctx = j.get();
    openProgress(j);
    try {
        g_thread = std::thread(work, j);
    } catch (...) {
        closeTitle(*j);
        brls::Dialog* d = j->dialog;
        j->dialog = nullptr;
        d->close([] {
            alert(brls::getStr("o2n_settings/files/start_failed"),
                  brls::getStr("o2n_settings/files/retry"));
        });
        return;
    }
    g_job = j;
    tick(j);
}

void stopFileCheck()
{
    if (g_job) {
        g_job->cancel = true;
    }
    if (g_thread.joinable()) {
        brls::Logger::info("file check: stopping it before the app exits");
        g_thread.join();
        brls::Logger::info("file check: stopped");
    }
    if (g_job) {
        closeTitle(*g_job);
    }
}
}
