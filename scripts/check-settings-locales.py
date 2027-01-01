#!/usr/bin/env python3
"""Verify the full Settings NRO translation catalog matrix."""
from collections import Counter
import argparse
import calendar
import json
from pathlib import Path
import re
import runpy
import shutil
from string import Formatter

ROOT = Path(__file__).resolve().parents[1]
UI = ROOT / "src/settings"
RES = UI / "res/i18n"
LOCALES = set("en-US zh-Hans zh-Hant ja ko de es fr it nl pt ru".split())
if not __debug__:
    raise SystemExit("Locale checks require Python assertions")
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--title-copies", type=Path, help="materialize --title resources in a build tree")
args = parser.parse_args()


def unique(pairs):
    obj = {}
    for k, v in pairs:
        assert k not in obj, f"Duplicate translation key: {k}"
        obj[k] = v
    return obj


def read(path, pfx=""):
    def flatten(obj, prefix):
        for k, v in obj.items():
            if isinstance(v, dict):
                yield from flatten(v, f"{prefix}{k}/")
            else:
                assert isinstance(v, str) and v.strip(), (path, k)
                assert not any(c in v for c in "\ufffd\u2581"), (path, k)
                yield f"{prefix}{k}", v
    return dict(flatten(json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique), pfx))


def placeholders(s):
    next_auto = 0
    fields = []
    for _, field, spec, conv in Formatter().parse(s):
        if field is not None:
            if field == "":
                field = str(next_auto)
                next_auto += 1
            fields.append((field, spec, conv))
    if next_auto:
        assert next_auto == len(fields), f"mixed placeholder indexing: {s!r}"
    return Counter(fields)


assert {p.name for p in RES.iterdir() if p.is_dir() and any(p.iterdir())} == LOCALES
code = "\n".join(p.read_text(encoding="utf-8") for p in UI.iterdir()
                 if p.suffix in {".cpp", ".hpp"})
raw = set(re.findall(r'getRawStr\(\s*"o2n_settings/([\w/]+)"', code))
for name in ("o2n_settings", "hints"):
    en = read(RES / "en-US" / f"{name}.json")
    for lang in sorted(LOCALES):
        data = read(RES / lang / f"{name}.json")
        assert data.keys() == en.keys(), (lang, name, en.keys() ^ data.keys())
        if name == "hints":
            assert data["exit"] != data["start_game"] and data["exit_hint"] != data["start_hint"]
        for k in data:
            assert placeholders(data[k]) == placeholders(en[k]), (lang, k)
            if k in raw:
                assert data[k].count("{}") == 1, (lang, k, "must keep a single name slot")
            if k.startswith("settings_model/"):
                assert "%" not in re.sub(r"%[us]", "", data[k]), (lang, k)
                assert re.findall(r"%[us]", data[k]) == re.findall(r"%[us]", en[k]), (lang, k)
    print(f"{name}: {len(en)} messages × {len(LOCALES)} locales")

en = read(RES / "en-US/o2n_settings.json")
refs = set(re.findall(r'"o2n_settings/([\w/]*\w)"', code))
model = (ROOT / "src/common/settings_model.c").read_text(encoding="utf-8")
model_refs = re.findall(r'(?:O2N_(?:MSG|STATUS)\(|\{)"([\w-]+)", "([^"]+)"(?:\)|\})', model)
for k, v in model_refs:
    assert en[f"settings_model/{k}"] == v, (k, v)
    refs.add(f"settings_model/{k}")
assert set(en) == refs, (set(en) - refs, refs - set(en))


# The lookup uses the original profile fragments as JSON keys, so existing
# installations are localized without rewriting the user's game.ini.
profile_texts = runpy.run_path(str(ROOT / "scripts/settings-profile-text.py"))["profile_texts"]
profile = set(profile_texts())
# The app can still open older game.ini files. Don't discard those translations
# just because a new upstream release no longer generates their English labels.
supported = set(read(RES / "en-US/o2n_profile.json"))
assert profile <= supported, ("new profile strings", sorted(profile - supported))


def check_numbers(lang, k, v):
    # East Asian dates write the month as a number *before* the day.
    # Check both sequences, not just how many numbers occur in the label.
    if lang in {"zh-Hans", "zh-Hant", "ja", "ko"} and k.startswith("On now, usually "):
        months = [str(list(calendar.month_name).index(m))
                  for m in re.findall(r"[A-Z][a-z]+", k[len("On now, usually "):])]
        assert months and re.findall(r"([0-9]+)[月월]", v) == months, (lang, k, v)
        v = re.sub(r"[0-9]+[月월]", "", v)
    assert re.findall(r"[0-9]+", k) == re.findall(r"[0-9]+", v), (lang, k)


for lang in sorted(LOCALES):
    p = RES / lang / "o2n_profile.json"
    translations = json.loads(p.read_text(encoding="utf-8"), object_pairs_hook=unique)
    assert set(translations) == supported, (lang, sorted(set(translations) ^ supported))
    for k, v in translations.items():
        assert isinstance(v, str) and v.strip() and not any(c in v for c in "\ufffd\u2581"), (lang, k)
        check_numbers(lang, k, v)
print(f"o2n_profile: {len(profile)} current + {len(supported-profile)} older × {len(LOCALES)} locales")

if args.title_copies:
    # Borealis always falls back to en-US, never to the parent locale. Generate
    # both paths from the same translations so --title only changes exit hints.
    build = args.title_copies.resolve()
    assert build != RES.resolve() and RES.resolve() not in build.parents
    for lang in sorted(LOCALES):
        source = RES / lang
        dest = build / (lang + "-title")
        dest.mkdir(exist_ok=True)
        for name in ("o2n_settings.json", "o2n_profile.json"):
            shutil.copyfile(source / name, dest / name)
        hints = read(source / "hints.json")
        hints.update(exit=hints["start_game"], exit_hint=hints["start_hint"])
        (dest / "hints.json").write_text(json.dumps(hints, ensure_ascii=False,
                                                   indent=2, sort_keys=True) + "\n", encoding="utf-8")
