// One game's tab: what it is, and its settings.ini as setting rows grouped
// by what they change. Every change is saved at once; the game reads it at
// its next start.
#include <cstdio>
#include <cstring>
#include <deque>
#include <vector>

#include "games.hpp"
#include "kit.hpp"
#include "locale.hpp"
#include <borealis/core/i18n.hpp>
#include "screens.hpp"

extern "C" {
#include "o2n/dump.h"
#include "o2n/npdm.h"
#include "o2n/settings_model.h"
#include "o2n/util.h"
}

namespace o2n::ui
{
namespace
{
// Choices of the log, trace and start rows, in the order of their values
// in settings.ini (o2n_level_name and the others).
class GameTab : public Page
{
  public:
    explicit GameTab(int index) : index(index)
    {
        Game& g = games()[index];
        path = g.settingsPath();
        o2n_config_load(&cfg, path.c_str());
        gi = g.info.get();
        giLoaded = g.hasInfo ? gi : nullptr;
        if (g.hasInfo) {
            o2n_config_game_defaults(&cfg, gi);
        }
        // Choices for options the game no longer declares are dropped (only
        // when its game.ini loaded, so a missing file loses nothing).
        if (g.hasInfo) {
            o2n_config_prune_options(&cfg, gi);
        }
        nrows = g.hasInfo ? o2n_option_rows(gi, rows, O2N_OPTION_MAX) : 0;
        build(g);
        refreshAll();
    }

  private:
    int index;
    std::string path;
    O2nConfig cfg;
    const O2nGameInfo* gi;
    const O2nGameInfo* giLoaded = nullptr; // gi when its game.ini loaded
    O2nOptionRow rows[O2N_OPTION_MAX];
    uint32_t nrows = 0;
    std::deque<Setting> settings; // rows keep references to their own element

    void refreshAll()
    {
        for (Setting& s : settings) {
            s.refresh();
        }
    }

    void save()
    {
        if (!o2n_config_save(&cfg, path.c_str())) {
            alert(brls::getStr("o2n_settings/game_tab/save_failed"), brls::getStr("o2n_settings/game_tab/cannot_write", path));
        }
        refreshAll();
    }

    void build(Game& g)
    {
        content->addView(hero(g));
        // No End button: a game ended from here (pm:shell) makes the system
        // say "The software was closed because an error occurred" (seen on
        // hardware). The HOME menu's own close does not. System keeps its
        // End button for a game stuck after that close.
        if (runningGame() == index) {
            auto c = card();
            c->setMarginTop(16);
            c->setBorderColor(color::warn());
            c->addView(text(brls::getStr("o2n_settings/game_tab/running"), 20, color::warn()));
            auto n = note(brls::getStr("o2n_settings/game_tab/apply_after_close"));
            n->setMarginTop(4);
            c->addView(n);
            content->addView(c);
        }

        // Graphics: the render resolution (both modes), how it reaches the
        // screen, the FPS limit, dynamic resolution and its floor, the
        // texture size, then the game's other shader swaps.
        content->addView(section(brls::getStr("o2n_settings/game_tab/graphics")));
        bool sized = g.hasInfo && o2n_graphics_rows(gi);
        if (sized) {
            addRenderRow();
            addUpscaleRow();
        }
        addFpsRow();
        if (sized && o2n_dynamic_rows(gi)) {
            addDynamicRow();
            addFloorRow();
        }
        addTextureRow();
        for (uint32_t r = 0; r < nrows; r++) {
            if (rows[r].swaps) {
                addOptionRow(r);
            }
        }

        bool other = false;
        for (uint32_t r = 0; r < nrows; r++) {
            other |= !rows[r].swaps;
        }
        if (other) {
            content->addView(section(brls::getStr("o2n_settings/game_tab/game_options")));
            for (uint32_t r = 0; r < nrows; r++) {
                if (!rows[r].swaps) {
                    addOptionRow(r);
                }
            }
        }

        content->addView(section(brls::getStr("o2n_settings/game_tab/extras")));
        addBool(brls::getStr("o2n_settings/game_tab/status_overlay"), &cfg.overlay, brls::getStr("o2n_settings/game_tab/status_overlay_hint"));
        addBool(brls::getStr("o2n_settings/game_tab/video"), &cfg.video_capture, brls::getStr("o2n_settings/game_tab/video_hint"));

        content->addView(section(brls::getStr("o2n_settings/game_tab/troubleshooting")));
        addBool(brls::getStr("o2n_settings/game_tab/diagnostics"), &cfg.diagnostics,
                brls::getStr("o2n_settings/game_tab/diagnostics_hint"));
        addBool(brls::getStr("o2n_settings/game_tab/per_draw"), &cfg.draw_timing,
                brls::getStr("o2n_settings/game_tab/per_draw_hint"));
        addBool(brls::getStr("o2n_settings/game_tab/glitch"), &cfg.draw_dump_sticks,
                brls::getStr("o2n_settings/game_tab/glitch_hint"));
        addLogLevel();
        addTrace(brls::getStr("o2n_settings/game_tab/syscall"), &cfg.svc_trace);
        addTrace(brls::getStr("o2n_settings/game_tab/service_log"), &cfg.ipc_trace);
        addBootStop();
        addRetryStop();

        content->addView(section(brls::getStr("o2n_settings/game_tab/reset")));
        content->addView(resetCard(g));

        content->addView(section(brls::getStr("o2n_settings/game_tab/details")));
        content->addView(details(g));

        // Not while the game runs: its files are open.
        if (runningGame() != index) {
            content->addView(section(brls::getStr("o2n_settings/game_tab/remove")));
            content->addView(removeCard(index));
        }
    }

    brls::View* hero(Game& g)
    {
        auto c = card();
        auto top = row();
        top->setJustifyContent(brls::JustifyContent::SPACE_BETWEEN);
        auto name = text(g.displayName(), 28);
        name->setSingleLine(true);
        name->setShrink(1);
        top->addView(name);
        brls::Box* state = !g.hasInfo              ? pill(brls::getStr("o2n_settings/game_tab/not_set_up"), color::bad())
                           : runningGame() == index ? pill(brls::getStr("o2n_settings/game_tab/running"), color::warn())
                                                    : pill(brls::getStr("o2n_settings/game_tab/installed"), color::good());
        state->setShrink(0);
        state->setMarginLeft(16);
        top->addView(state);
        c->addView(top);
        auto s = note(g.hasInfo ? brls::getStr("o2n_settings/game_tab/title_id", hex16(g.info->title_id))
                                : brls::getStr("o2n_settings/game_tab/missing_ini"),
                      17);
        s->setMarginTop(4);
        c->addView(s);
        return c;
    }

    void addOptionRow(uint32_t r)
    {
        settings.emplace_back();
        Setting& s = settings.back();
        char title[96];
        o2n_option_row_title(gi, &rows[r], title, sizeof(title));
        const O2nOptionRow* row = &rows[r];
        if (!row->group) {
            auto cell = new brls::BooleanCell();
            cell->init(profileText(title), o2n_option_row_choice(gi, &cfg, row) != 0, [this, row](bool on) {
                if (!o2n_option_row_set(gi, &cfg, row, on ? 1 : 0)) {
                    noRoom();
                }
                save();
            });
            s.cell = cell;
            s.refresh = [this, row, cell, &s] {
                cell->setOn(o2n_option_row_choice(gi, &cfg, row) != 0, false);
                char n[256];
                o2n_option_row_note(gi, &cfg, row, n, sizeof(n));
                setNote(s, profileText(n));
            };
        } else {
            auto cell = new brls::SelectorCell();
            cell->init(profileText(title), choices(row), o2n_option_row_choice(gi, &cfg, row), [this, row](int c) {
                if (!o2n_option_row_set(gi, &cfg, row, c)) {
                    noRoom();
                }
                save();
            });
            s.cell = cell;
            s.refresh = [this, row, cell, &s] {
                cell->setData(choices(row));
                cell->setSelection(o2n_option_row_choice(gi, &cfg, row), true);
                char n[256];
                o2n_option_row_note(gi, &cfg, row, n, sizeof(n));
                setNote(s, profileText(n));
            };
        }
        addSetting(content, s);
    }

    std::vector<std::string> choices(const O2nOptionRow* row)
    {
        std::vector<std::string> v;
        for (uint32_t c = 0; c < o2n_option_row_choices(row); c++) {
            char t[64];
            o2n_option_row_value(gi, &cfg, row, (int)c, t, sizeof(t));
            v.push_back(profileText(t));
        }
        return v;
    }

    void addFpsRow()
    {
        settings.emplace_back();
        Setting& s = settings.back();
        std::vector<std::string> v;
        for (uint32_t i = 0; i < o2n_fps_choice_count(giLoaded); i++) {
            uint32_t f = o2n_fps_choice_value(giLoaded, i);
            v.push_back(f ? std::to_string(f) + " fps" : brls::getStr("o2n_settings/game_tab/off"));
        }
        auto cell = new brls::SelectorCell();
        cell->init(brls::getStr("o2n_settings/game_tab/fps"), v, (int)o2n_fps_choice_index(giLoaded, cfg.fps_limit),
                   [this](int i) {
                       cfg.fps_limit = o2n_fps_choice_value(giLoaded, (uint32_t)i);
                       save();
                   });
        s.cell = cell;
        s.refresh = [this, cell, &s] {
            cell->setSelection((int)o2n_fps_choice_index(giLoaded, cfg.fps_limit), true);
            setNote(s, o2n_fps_note(giLoaded, &cfg));
        };
        addSetting(content, s);
    }

    // A selector of the Graphics rows: its choices, the current one, what a
    // choice sets, its note and whether it does nothing now (warning colour).
    void addGraphicsRow(const std::string& title, std::vector<std::string> values,
                        std::function<int()> get, std::function<void(int)> set,
                        std::function<void(char*, size_t)> about, std::function<bool()> idle)
    {
        settings.emplace_back();
        Setting& s = settings.back();
        auto cell = new brls::SelectorCell();
        cell->init(title, values, get(), [this, set](int i) {
            set(i);
            save();
        });
        s.cell = cell;
        s.refresh = [cell, get, about, idle, &s] {
            cell->setSelection(get(), true);
            bool off = idle();
            cell->setDetailTextColor(off ? color::warn() : color::accent());
            char n[256];
            about(n, sizeof(n));
            setNote(s, profileText(n), off ? color::warn() : color::secondary());
        };
        addSetting(content, s);
    }

    std::vector<std::string> sizes(uint32_t first)
    {
        std::vector<std::string> v;
        O2nSize list[O2N_RENDER_SIZE_MAX];
        uint32_t n = o2n_render_sizes(gi, list, O2N_RENDER_SIZE_MAX);
        for (uint32_t i = first; i < n; i++) {
            char t[16];
            o2n_size_text(gi, i, t, sizeof(t));
            v.push_back(t);
        }
        return v;
    }

    void addRenderRow()
    {
        addGraphicsRow(
            brls::getStr("o2n_settings/game_tab/render"), sizes(0), [this] { return (int)o2n_render_choice(gi, &cfg); },
            [this](int i) { o2n_render_set(gi, &cfg, (uint32_t)i); },
            [this](char* n, size_t sz) { o2n_render_note(gi, &cfg, n, sz); },
            [] { return false; });
    }

    void addUpscaleRow()
    {
        std::vector<std::string> v;
        for (uint32_t i = 0; i < o2n_upscale_choices(gi); i++) {
            char t[64];
            o2n_upscale_value(gi, i, t, sizeof(t));
            v.push_back(profileText(t));
        }
        addGraphicsRow(
            brls::getStr("o2n_settings/game_tab/upscale"), v, [this] { return (int)o2n_upscale_choice(gi, &cfg); },
            [this](int i) { o2n_upscale_set(gi, &cfg, (uint32_t)i); },
            [this](char* n, size_t sz) { o2n_upscale_note(gi, &cfg, n, sz); },
            [this] { return o2n_upscale_inactive(gi, &cfg); });
    }

    // A toggle: when on but idle, only its note takes the warning colour
    // (the cell's own on/off text sets its colour after each toggle).
    void addDynamicRow()
    {
        settings.emplace_back();
        Setting& s = settings.back();
        auto cell = new brls::BooleanCell();
        cell->init(brls::getStr("o2n_settings/game_tab/dynamic"), cfg.dynamic, [this](bool on) {
            cfg.dynamic = on;
            save();
        });
        s.cell = cell;
        s.refresh = [this, cell, &s] {
            cell->setOn(cfg.dynamic, false);
            char n[256];
            o2n_dynamic_note(gi, &cfg, n, sizeof(n));
            setNote(s, n, o2n_dynamic_inactive(gi, &cfg) ? color::warn() : color::secondary());
        };
        addSetting(content, s);
    }

    void addFloorRow()
    {
        addGraphicsRow(
            brls::getStr("o2n_settings/game_tab/floor"), sizes(1), [this] { return (int)o2n_floor_choice(gi, &cfg); },
            [this](int i) { o2n_floor_set(gi, &cfg, (uint32_t)i); },
            [this](char* n, size_t sz) { o2n_floor_note(gi, &cfg, n, sz); },
            [this] { return o2n_floor_inactive(gi, &cfg); });
    }

    void addTextureRow()
    {
        std::vector<std::string> v;
        for (uint32_t i = 0; i < o2n_texture_choices(); i++) {
            char t[16];
            o2n_texture_value(i, t, sizeof(t));
            v.push_back(t);
        }
        addGraphicsRow(
            brls::getStr("o2n_settings/game_tab/textures"), v, [this] { return (int)o2n_texture_choice(&cfg); },
            [this](int i) { o2n_texture_set(&cfg, (uint32_t)i); },
            [this](char* n, size_t sz) { o2n_texture_note(&cfg, n, sz); },
            [] { return false; });
    }

    void addBool(const std::string& title, bool* value, const std::string& about)
    {
        settings.emplace_back();
        Setting& s = settings.back();
        auto cell = new brls::BooleanCell();
        cell->init(title, *value, [this, value](bool on) {
            *value = on;
            save();
        });
        s.cell = cell;
        s.refresh = [cell, value, about, &s] {
            cell->setOn(*value, false);
            setNote(s, about);
        };
        addSetting(content, s);
    }

    void addSelector(const std::string& title, std::vector<std::string> values,
                     std::function<int()> get, std::function<void(int)> set,
                     std::function<std::string()> about)
    {
        settings.emplace_back();
        Setting& s = settings.back();
        auto cell = new brls::SelectorCell();
        cell->init(title, values, get(), [this, set](int i) {
            set(i);
            save();
        });
        s.cell = cell;
        s.refresh = [cell, get, about, &s] {
            cell->setSelection(get(), true);
            setNote(s, about());
        };
        addSetting(content, s);
    }

    void addLogLevel()
    {
        /* The list starts with Off (O2N_LOG_OFF, -1). */
        addSelector(brls::getStr("o2n_settings/game_tab/log_detail"), {brls::getStr("o2n_settings/game_tab/off"), brls::getStr("o2n_settings/game_tab/errors_only"), brls::getStr("o2n_settings/game_tab/normal"), brls::getStr("o2n_settings/game_tab/debug"), brls::getStr("o2n_settings/game_tab/everything")}, [this] { return cfg.log_level + 1; },
                    [this](int i) { cfg.log_level = i - 1; },
                    [] {
                        return std::string(brls::getStr("o2n_settings/game_tab/off_hint"));
                    });
    }

    void addTrace(const std::string& title, O2nTraceMode* mode)
    {
        addSelector(title, {brls::getStr("o2n_settings/game_tab/off"),
                            brls::getStr("o2n_settings/game_tab/trace_first"),
                            brls::getStr("o2n_settings/game_tab/trace_all")}, [mode] { return (int)*mode; },
                    [mode](int i) { *mode = (O2nTraceMode)i; },
                    [] {
                        return std::string(brls::getStr("o2n_settings/game_tab/trace_hint"));
                    });
    }

    void addBootStop()
    {
        addSelector(brls::getStr("o2n_settings/game_tab/start_mode"), {brls::getStr("o2n_settings/game_tab/self_test"), brls::getStr("o2n_settings/game_tab/load_only"), brls::getStr("o2n_settings/game_tab/normal")}, [this] { return (int)cfg.boot_stop; },
                    [this](int i) { cfg.boot_stop = (O2nBootStop)i; },
                    [] { return std::string(); });
    }

    void addRetryStop()
    {
        std::vector<std::string> v;
        for (uint32_t i = 0; i < o2n_retry_choice_count(); i++) {
            uint32_t n = o2n_retry_choice_value(i);
            v.push_back(n ? brls::getStr("o2n_settings/game_tab/after_count", n) : brls::getStr("o2n_settings/game_tab/off"));
        }
        addSelector(brls::getStr("o2n_settings/game_tab/stop_errors"), v,
                    [this] { return (int)o2n_retry_choice_index(cfg.retry_stop); },
                    [this](int i) { cfg.retry_stop = o2n_retry_choice_value((uint32_t)i); },
                    [this] {
                        return std::string(cfg.retry_stop
                                               ? brls::getStr("o2n_settings/game_tab/stop_errors_hint")
                                               : "");
                    });
    }

    brls::View* details(Game& g)
    {
        auto c = card();
        char err[160];
        static O2nDump d;
        std::string lines = brls::getStr("o2n_settings/game_tab/folder") + g.folder;
        if (o2n_dump_discover(g.dir().c_str(), &d, err, sizeof(err)) != 0) {
            brls::Logger::debug("dump discovery: {}", err);
            lines += brls::getStr("o2n_settings/game_tab/game_files") +
                     (d.exefs[0] == 0 || d.module_count == 0
                         ? brls::getStr("o2n_settings/game_tab/dump_no_main")
                         : !d.has_npdm ? brls::getStr("o2n_settings/game_tab/dump_no_npdm")
                                      : brls::getStr("o2n_settings/game_tab/dump_no_rtld"));
        } else {
            lines += brls::getStr("o2n_settings/game_tab/exefs") + std::to_string(d.exefs_version) + brls::getStr("o2n_settings/game_tab/romfs") +
                     (d.romfs[0] ? brls::getStr("o2n_settings/game_tab/found") : brls::getStr("o2n_settings/game_tab/missing")) + brls::getStr("o2n_settings/game_tab/modules");
            for (uint32_t k = 0; k < d.module_count; k++) {
                lines += std::string(" ") + d.modules[k];
            }
            std::string np = std::string(d.exefs) + "/main.npdm";
            static uint8_t buf[0x4000];
            FILE* f = std::fopen(np.c_str(), "rb");
            size_t n = f ? std::fread(buf, 1, sizeof(buf), f) : 0;
            if (f) {
                std::fclose(f);
            }
            O2nNpdm npdm;
            if (n && o2n_npdm_parse(buf, n, &npdm, err, sizeof(err)) == 0) {
                lines += brls::getStr("o2n_settings/game_tab/game_platform",
                                      npdm.switch2 ? "Switch 2" : "Switch 1");
                lines += brls::getStr("o2n_settings/game_tab/main_thread", npdm.main_priority,
                                      npdm.main_core, npdm.main_stack_size);
            } else {
                if (n) brls::Logger::debug("NPDM: {}", err);
                lines += std::string("\nmain.npdm: ") + (n ? brls::getStr("o2n_settings/game_tab/npdm_invalid")
                                                       : brls::getStr("o2n_settings/game_tab/cannot_read"));
            }
        }
        c->addView(note(lines, 17));
        return c;
    }

    // Every setting of the game back to its default: its settings.ini is
    // deleted, so it starts as after a fresh install (o2n_config_reset).
    brls::View* resetCard(Game& g)
    {
        auto c = card();
        c->addView(note(brls::getStr("o2n_settings/game_tab/reset_hint"), 17));
        auto buttons = row();
        buttons->setMarginTop(14);
        auto b = button(brls::getStr("o2n_settings/game_tab/reset_defaults"), ButtonKind::Plain, [this, name = g.displayName()] {
            confirm(
                brls::getStr("o2n_settings/game_tab/reset_confirm", name), brls::getStr("o2n_settings/game_tab/reset"),
                [this] {
                    if (!o2n_config_reset(&cfg, giLoaded, path.c_str())) {
                        alert(brls::getStr("o2n_settings/game_tab/reset_failed"), brls::getStr("o2n_settings/game_tab/cannot_delete", path));
                        return;
                    }
                    refreshAll();
                    toast(brls::getStr("o2n_settings/game_tab/settings_reset"));
                },
                true);
        });
        b->setWidth(304);
        buttons->addView(b);
        c->addView(buttons);
        return c;
    }

    void noRoom()
    {
        alert(brls::getStr("o2n_settings/game_tab/too_many"), brls::getStr("o2n_settings/game_tab/too_many_hint", O2N_OPTION_MAX));
    }

};
}

brls::View* makeGameTab(int index)
{
    return new GameTab(index);
}
}
