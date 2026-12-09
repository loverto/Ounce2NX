#!/usr/bin/env python3
"""List app-owned text from the game profiles used to generate game.ini."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
TECHNICAL = re.compile(r"(?:[0-9]+(?:/[0-9]+)?|FSR 1)$")


def profile_texts():
    texts = set()
    for path in (ROOT / "games").rglob("*.ini"):
        for line in path.read_text(encoding="utf-8").splitlines():
            match = re.fullmatch(r"\s*(option|note)\s*=\s*(.*?)\s*", line)
            if not match:
                continue
            kind, value = match.groups()
            fields = value.split(maxsplit=2 if kind == "option" else 1)
            if kind == "option" and len(fields) == 3:
                texts.update(fields[2].split(": ", 1))
            if kind == "note" and len(fields) == 2:
                texts.add(fields[1])
    return sorted(t for t in texts if not TECHNICAL.fullmatch(t))


if __name__ == "__main__":
    print("\n".join(profile_texts()))
