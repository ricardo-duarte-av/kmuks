#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generates src/data/emoji.json, kmuks' emoji list, from iamcal/emoji-data (MIT licence).

Usage: tools/generate-emoji.py path/to/emoji.json
(https://raw.githubusercontent.com/iamcal/emoji-data/master/emoji.json)

Output: {"categories": [...], "emoji": [{"u": text, "n": name, "s": [shortcodes], "c": category}]}
in the usual picker order, without skin tone components.
"""
import json
import os
import sys

CATEGORIES = [
    "Smileys & Emotion", "People & Body", "Animals & Nature", "Food & Drink",
    "Travel & Places", "Activities", "Objects", "Symbols", "Flags",
]


def text(unified):
    return "".join(chr(int(cp, 16)) for cp in unified.split("-"))


def main():
    with open(sys.argv[1], encoding="utf-8") as f:
        data = json.load(f)
    out = []
    for e in sorted(data, key=lambda e: e["sort_order"]):
        if e["category"] not in CATEGORIES:
            continue
        name = (e.get("name") or e["short_name"]).title()
        out.append({
            "u": text(e["unified"]),
            "n": name,
            "s": e["short_names"],
            "c": CATEGORIES.index(e["category"]),
        })
    dest = os.path.join(os.path.dirname(__file__), "..", "src", "data", "emoji.json")
    with open(dest, "w", encoding="utf-8") as f:
        json.dump({"categories": CATEGORIES, "emoji": out}, f, ensure_ascii=False, separators=(",", ":"))
        f.write("\n")
    print(f"{len(out)} emoji -> {os.path.normpath(dest)}")


if __name__ == "__main__":
    main()
