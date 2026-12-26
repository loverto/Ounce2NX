// Transfer files: the SD card shows up on the computer at the other end of
// the USB cable (o2n/mtp.h), as long as the page is open.
#include <borealis/core/i18n.hpp>

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>

#include "install.h"
#include "kit.hpp"
#include "screens.hpp"
#include "usb.h"

namespace o2n::ui
{
namespace
{
struct Transfer
{
    std::atomic<bool> leave{false}; // the page closes
    std::mutex lock;                // for now
    O2nMtpNow now{};
    O2nMtpPort port{};
    O2nMtpCard card{};
    bool usb = false;
    bool shown = true; // the page is there; the UI thread's
};
using Transferring = std::shared_ptr<Transfer>;

Transferring g_transfer;
std::thread g_thread;

bool left(void* ctx)
{
    return static_cast<Transfer*>(ctx)->leave;
}

void take(void* ctx, const O2nMtpNow* now)
{
    auto t = static_cast<Transfer*>(ctx);
    std::lock_guard<std::mutex> hold(t->lock);
    t->now = *now;
}

class TransferPage : public Pane
{
  public:
    explicit TransferPage(Transferring transfer) : t(std::move(transfer))
    {
        addResult(brls::getStr("o2n_settings/system/ready"), color::good(),
                  brls::getStr("o2n_settings/system/transfer_ready"));
        cable = fact(brls::getStr("o2n_settings/system/usb_cable"));
        file = fact(brls::getStr("o2n_settings/system/copying"));
        progress = fact(brls::getStr("o2n_settings/system/progress"));
        files = fact(brls::getStr("o2n_settings/system/files_copied"));
        refresh();
    }

    ~TransferPage() override
    {
        t->shown = false;
        stopTransfer();
        gamesChanged();
    }

  private:
    Transferring t;
    Row *cable, *file, *progress, *files;

    Row* fact(const std::string& name)
    {
        auto r = new Row(name, Row::Kind::Fact);
        add(r);
        return r;
    }

    void refresh()
    {
        O2nMtpNow now;
        {
            std::lock_guard<std::mutex> hold(t->lock);
            now = t->now;
        }
        cable->setValue(
            !t->usb                  ? brls::getStr("o2n_settings/system/unavailable")
            : o2n_ui_usb_connected() ? brls::getStr("o2n_settings/system/connected")
                                     : brls::getStr("o2n_settings/system/disconnected"));
        file->setValue(now.name[0] ? fit(now.name, 20, 700)
                                   : brls::getStr("o2n_settings/system/none_copying"));
        progress->setValue(!now.name[0] ? brls::getStr("o2n_settings/system/no_progress")
                           : now.total  ? brls::getStr("o2n_settings/system/size_progress",
                                                      sizeText(now.done), sizeText(now.total))
                                        : sizeText(now.done));
        files->setValue(std::to_string(now.files));
        brls::delay(500, [this, transfer = t] {
            if (transfer->shown) {
                refresh();
            }
        });
    }
};
}

void openTransfer()
{
    stopTransfer();
    auto t = std::make_shared<Transfer>();
    t->usb = o2n_ui_usb_open(O2N_USB_FILES, &t->port);
    o2n_ui_card(&t->card);
    g_transfer = t;
    openPage(ROW_TRANSFER(), new TransferPage(t));
    if (t->usb) {
        o2n_ui_stay_awake(true);
        g_thread = std::thread([t] {
            O2nMtpWatch watch = {left, take, t.get()};
            o2n_mtp_serve(&t->port, &t->card, &watch);
        });
    }
}

void stopTransfer()
{
    if (!g_transfer) {
        return;
    }
    g_transfer->leave = true;
    if (g_thread.joinable()) {
        g_thread.join();
    }
    if (g_transfer->usb) {
        o2n_ui_usb_close();
        o2n_ui_stay_awake(false);
    }
    g_transfer.reset();
}
}
