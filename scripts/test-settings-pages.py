#!/usr/bin/env python3
"""Exercise the real desktop Settings view tree with synthetic SD data.

Run after scripts/build-settings.sh desktop, from an X/Wayland session or
via xvfb-run. No Switch, game binaries, or live SD data are used.
"""
from concurrent.futures import ThreadPoolExecutor
import argparse
import json
import os
from pathlib import Path
import re
import signal
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BASE = ROOT / "src/settings/res/i18n"
BUILD = ROOT / "build/settings-desktop"


def make_sd(sd):
    items = (
        ("fast-fusion", "Fast Fusion", "Ambient occlusion"),
        ("mariotennis", "Mario Tennis Fever", "Nearby shadow map"),
        ("pokopia", "Pokopia", "Audio filters"),
    )
    for i, (folder, title, _) in enumerate(items):
        g = sd / "games" / folder
        g.mkdir(parents=True)
        profile = ROOT / "games" / folder
        lines = [f"name = {title}", f"title_id = 0x010000000000{i:04X}"]
        for patch in sorted(profile.glob("patches/*.ini")):
            for line in patch.read_text().splitlines():
                if re.match(r"^(option|note|scene_size|patch|shader_swap|upscale)\s*=", line):
                    lines.append(line)
        (g / "game.ini").write_text("\n".join(lines) + "\n")
        (g / "logs").mkdir()
        (g / "logs/last.log").write_text("synthetic game log\n")
        if i > 0:
            (g / "exefs").mkdir()
            (g / "exefs/main").touch()
            (g / "exefs/rtld").touch()
            data = bytearray(0x400)
            if i == 2:
                data[:4] = b"META"
                struct.pack_into("<IIII", data, 0x70, 0x80, 0x40, 0xC0, 0x240)
                data[0x80:0x84] = b"ACI0"
                data[0x2C0:0x2C4] = b"ACID"
            (g / "exefs/main.npdm").write_bytes(data)
    # Show a folder whose game.ini is missing as well.
    (sd / "games/zzz-unconfigured").mkdir()
    (sd / "logs").mkdir()
    (sd / "logs/last-summary.txt").write_text("Boot failed: synthetic QA fixture.\n")
    (sd / "logs/last.log").write_text("synthetic QA fixture\n")
    return items


def audit(lang, out):
    def read(name):
        return json.loads((BASE / lang / f"{name}.json").read_text())
    d, h, p = read("o2n_settings"), read("hints"), read("o2n_profile")
    g, c, r = d["game_tab"], d["console_tab"], d["remove_page"]
    folder = out / lang
    folder.mkdir()
    sd, empty = folder / "sd", folder / "empty"
    items = make_sd(sd)
    empty.mkdir()
    cases = {}
    def expect(key): return "expect " + key.split("\n")[0].strip()
    def click(label): return "click " + label
    cases["empty"] = (empty, [
        expect(c["no_games"]), expect(c["no_games_hint"].split("{}")[0]),
        "shot empty", "tab 2", expect(c["last_run"]), expect(c["never_run"]),
        "tab 3", expect(c["open_source"]), expect(c["license_location"]), "shot about", "quit",
    ], "")
    script = []
    for i, (_, _, key) in enumerate(items):
        script += [f"tab {i}", expect(p[key]), expect(g["graphics"]),
                   expect(g["details"]), expect(g["troubleshooting"]),
                   expect((g["dump_no_main"], g["npdm_invalid"], "Switch 1")[i]), f"shot game-{i}"]
        if lang != "en-US" and p[key] != key:
            script += ["absent " + key]
    script += ["tab 3", expect(g["missing_ini"]), "tab 2",
               click(g["syscall"]), expect(g["trace_first"]), expect(g["trace_all"]),
               "shot trace", "press b", click(g["reset_defaults"]),
               expect(g["reset_confirm"].format("Pokopia")), expect(h["cancel"]),
               "shot reset", click(h["cancel"]), "tab 1",
               click(r["remove_files"]), expect(r["sd"]), expect(r["part_logs"]),
               "shot remove", click(r["part_logs"]), click(r["remove"]),
               expect(r["remove_confirm"].split("\n")[0].format("Mario Tennis Fever")),
               "shot remove-confirm", click(h["cancel"]), "press b", click(r["uninstall_game"]),
               expect(r["uninstall_confirm"].split("\n")[0].format("Mario Tennis Fever")),
               "shot uninstall", click(h["cancel"]),
               "tab 5", expect(c["run_boot_failed"]), "absent Boot failed:",
               click(c["end_game"]), expect(c["end_confirm"].split("\n")[0].format("Pokopia")),
               "shot end-game", click(h["cancel"]),
               click(c["check_icons"]), expect(c["old_icon"]), expect(c["empty_icons_confirm"].lstrip()),
               "shot icon-cache", click(h["cancel"]),
               click(c["delete_logs"]), expect(c["delete_all_logs"]),
               "shot delete-logs", click(h["cancel"]), "shot system",
               "tab 6", expect(c["files"]), expect(c["license_location"]), "quit"]
    cases["games"] = (sd, script, "0100000000000002")
    cases["errors"] = (sd, [
        "tab 5", click(c["end_game"]), click(c["end_game"]),
        expect(c["end_failed"]), expect(c["service_error"].format("pm:shell", "0x1234")),
        "shot end-error", click(h["ok"]),
        click(c["check_icons"]), click(c["empty_cache"]),
        expect(c["empty_failed"]), expect(c["service_error"].format("ns", "0x1234")),
        "shot cache-error", click(h["ok"]), "quit",
    ], "0100000000000002")
    for name, (root, commands, running) in cases.items():
        commands.insert(0, "wait 300")
        spec = folder / f"{name}.txt"
        spec.write_text("\n".join(commands) + "\n", encoding="utf-8")
        env = dict(os.environ, O2N_UI_LANG=lang, O2N_SD_ROOT=str(root),
                   O2N_UI_SCRIPT=str(spec), O2N_UI_SHOTS=str(folder),
                   O2N_UI_APP_TID=running, O2N_UI_ICON="different",
                   O2N_UI_ERROR="1234" if name == "errors" else "",
                   LIBGL_ALWAYS_SOFTWARE="1", SDL_AUDIODRIVER="dummy",
                   ASAN_OPTIONS="detect_leaks=0")
        log = folder / f"{name}.log"
        with log.open("wb") as f:
            p = subprocess.Popen(
                ["xvfb-run", "-a", "-s", "-screen 0 1280x720x24", str(BUILD/"o2n-settings")],
                cwd=BUILD, env=env, stdout=f, stderr=subprocess.STDOUT, start_new_session=True,
            )
            try:
                p.wait(timeout=150)
            except subprocess.TimeoutExpired:
                os.killpg(p.pid, signal.SIGKILL)
                p.wait()
                raise RuntimeError(f"{lang}/{name}: graphical walkthrough timed out; see {log}")
        if p.returncode:
            raise RuntimeError(f"{lang}/{name}: {log}\n" + "\n".join(log.read_text(errors="replace").splitlines()[-26:]))
        expected = sum(c.startswith(("expect ", "absent ")) for c in commands)
        text = log.read_text(errors="replace")
        n = sum("script: expect passed" in row or "script: absent passed" in row for row in text.splitlines())
        assert n == expected, (lang, name, n, expected)
    print(f"{lang}: {len(cases)} runs passed", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=Path, default=None)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("locales", nargs="*", default=sorted(p.name for p in BASE.iterdir()))
    args = parser.parse_args()
    out = args.out.resolve() if args.out else Path(tempfile.mkdtemp(prefix="settings-pages-"))
    out.mkdir(exist_ok=True)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        list(pool.map(lambda lang: audit(lang, out), args.locales))
    print(out)
