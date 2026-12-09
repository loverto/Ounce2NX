#!/usr/bin/env python3
"""Verify the full Settings NRO translation catalog matrix."""
from collections import Counter
import json
from pathlib import Path
import re
from string import Formatter

ROOT = Path(__file__).resolve().parents[1]
UI = ROOT / "src/settings"
RES = UI / "res/i18n"
LOCALES = set("en-US zh-Hans zh-Hant ja ko de es fr it nl pt ru".split())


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


assert {p.name for p in RES.iterdir() if p.is_dir()} == LOCALES
for name in ("o2n_settings", "hints"):
    en = read(RES / "en-US" / f"{name}.json")
    for lang in sorted(LOCALES):
        data = read(RES / lang / f"{name}.json")
        assert data.keys() == en.keys(), (lang, name, en.keys() ^ data.keys())
        for k in data:
            assert placeholders(data[k]) == placeholders(en[k]), (lang, k)
            if k.startswith("settings_model/"):
                assert "%" not in data[k].replace("%u", ""), (lang, k)
                assert data[k].count("%u") == en[k].count("%u"), (lang, k)
    print(f"{name}: {len(en)} messages × {len(LOCALES)} locales")

en = read(RES / "en-US/o2n_settings.json")
refs = {k for f in UI.glob("*.cpp") for k in
        re.findall(r'"o2n_settings/([\w/]*\w)"', f.read_text(encoding="utf-8"))}
model = (ROOT / "src/common/settings_model.c").read_text(encoding="utf-8")
model_refs = dict(re.findall(r'O2N_MSG\("([a-z_0-9]+)", "([^"]*)"\)', model))
for k, v in model_refs.items():
    assert en[f"settings_model/{k}"] == v, (k, v)
refs.update(f"settings_model/{k}" for k in model_refs)
assert set(en) == refs, (set(en) - refs, refs - set(en))
