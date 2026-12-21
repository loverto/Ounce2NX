# Settings app

The homebrew NRO (`build/Ounce2NX.nro`). It lists the games under
`sdmc:/switch/ounce2nx/games/` and edits each game's `settings.ini`. It also
shows the last run, ends a game that is still running and empties the HOME
menu's icon cache. It does not start games and does not link the runtime.
How to use it: [`docs/usage.md`](../../docs/usage.md#settings-app).

The screens are C++17 on [borealis](https://github.com/xfangfang/borealis)
(xfangfang's fork, Apache 2.0), which `scripts/bootstrap.sh` clones to
`external/borealis` at a fixed commit. `scripts/build-settings.sh` builds it
with CMake: `switch` for the console (deko3d), `desktop` for the PC (SDL2,
AddressSanitizer).

| File | Contents |
|---|---|
| `main.cpp` | start-up: borealis, the system font, the style |
| `kit.*` | palette, cards, setting rows with a note, buttons, dialogs; `Page`, which also scrolls with Up and Down where no button is left |
| `games.*` | the game list, paths, the running application |
| `game_tab.cpp` | one game's settings, grouped into sections; its version and DLC rows (`o2n/content.h`) and its Reset card (`o2n_config_reset`) |
| `console_tab.cpp` | System (last run, running now, icon cache, logs); About; the tab frame |
| `remove_page.cpp` | a game's Remove card: Remove files and Uninstall game (rules in `o2n/remove.h`) |
| `platform.h` | the console services the app uses, behind one seam |
| `platform_switch.c` | pm:dmnt, pm:shell, ns |
| `platform_desktop.c` | answers from environment variables (screenshots) |
| `script.cpp` | desktop only: scripted presses and screenshots |
| `res/` | the app's own romfs files; `icon.jpg` is the NRO icon |

What a game's options show (rows, choices, notes, "inactive") is decided in
`src/common/settings_model.c`, plain C; the screens only draw
it. Keep the wording short and plain: a title of a few words, a note of one
sentence that says what the choice does, and nothing a value already says.
A new setting is added to `include/o2n/config.h`, `game_tab.cpp` and
`config/settings.ini.example` together.

The settings NRO follows the Switch system language: English, French, German,
Spanish, Italian, Dutch, Portuguese, Russian, Japanese, Korean, and both
Simplified and Traditional Chinese. Regional OS codes select the corresponding
catalog; unknown languages fall back to English. On a desktop settings build,
use e.g. `O2N_UI_LANG=zh-TW` to exercise another locale.
Built-in screens, last-run status and bundled game profiles use the catalogs.
Game names, paths, raw logs, low-level error details and custom profile strings
retain their source wording. Keep the locale files under `res/i18n/` in sync
when adding a message. The NRO build checks catalog coverage and placeholders.

Run the desktop page walkthrough after building the desktop Settings app:

```sh
python3 scripts/test-settings-pages.py
```

It uses Xvfb, temporary game metadata, and scripted controller actions.
This is not a substitute for verifying fonts and layout on the console.
