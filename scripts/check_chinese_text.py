#!/usr/bin/env python3
"""Checks that no label is left in English only, and keeps the list for a Chinese reader current.

    scripts/check_chinese_text.py            fail if a screen draws a bare English label, or the list is out of date
    scripts/check_chinese_text.py --write    write docs/chinese_text.md from src/app/text/strings.hpp
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIST = ROOT / "docs/chinese_text.md"
ENTRY = re.compile(r'^    \{"((?:[^"\\]|\\.)*)", "((?:[^"\\]|\\.)*)"\},$|^    // (.+)$')
SCREENS = ["src/app/ui/menus.cpp", "src/app/ui/hud.cpp", "src/app/ui/career_screen.cpp", "src/app/ui/home_model.cpp",
           "src/app/ui/hud_layout.cpp", "src/app/ui/career_model.cpp", "src/app/career/rivals.cpp", "src/app/text/names.cpp",
           "src/app/text/match_text.cpp", "src/app/ui/training_model.cpp", "src/app/ui/training_screen.cpp", "src/app/ui/online_model.cpp",
           "src/app/ui/online_screen.cpp", "src/app/ui/cues_screen.cpp", "src/app/ui/cues_model.cpp", "src/app/ui/card_model.cpp", "src/app/ui/card_screen.cpp",
           "src/app/ui/card_view.cpp", "src/app/ui/store_model.cpp", "src/app/ui/store_screen.cpp"]
STRING = re.compile(r'(\w+\(\s*)?"((?:[^"\\\n]|\\.)*)"')
# Keys on the keyboard, and the English name the code compares with
SAME = {"You", "Tab", "Esc", "Shift", "F  ·  F11  ·  Alt+Enter", "Q  ·  Shift + Q",
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-"}  # What a controller can write a name with


def bare_labels() -> list[str]:
    hits = []
    for name in SCREENS:
        text = re.sub(r"//[^\n]*", "", (ROOT / name).read_text(encoding="utf-8"))
        text = re.sub(r'^#include.*$', "", text, flags=re.M)
        if name.endswith("rivals.cpp"):  # Its table holds Keys, checked by the compiler
            text = text[text.index("const char* styleName"):]
        text = re.sub(r"constexpr std::array<text::Key,[^;]*;", "", text)  # The compiler checks these too
        for m in STRING.finditer(text):
            call, label = m.group(1) or "", m.group(2)
            if re.match(r"(tr|trf)\(", call) or label in SAME or not re.search(r"[A-Z][a-z]|[a-z] [a-z]", label):
                continue
            hits.append(f'{name}: "{label}"')
    for name in ("src/app/game_app.cpp", "src/app/online_play.cpp", "src/app/card_play.cpp", "src/app/store_play.cpp"):
        app = (ROOT / name).read_text(encoding="utf-8")
        hits += [f"{name}: {m.group(0)}" for m in re.finditer(r'(?:(?:toast|showFatalError)\((?:std::string\()?|n\.\w+ = )"[^"]*"', app)]
    return hits


def reader_list() -> str:
    source = (ROOT / "src/app/text/strings.hpp").read_text(encoding="utf-8")
    source = source[source.index("kStrings[] = {"):]
    source = source[:source.index("\n};")]
    out = ["# The game's text in English and Chinese", "",
           "For a Chinese reader to check. Written by `scripts/check_chinese_text.py --write` from `src/app/text/strings.hpp`,",
           "which is where to change it. `{0}` and `{1}` stand for a name or a number.", ""]
    for line in source.split("\n"):
        m = ENTRY.match(line)
        if not m:
            continue
        if m.group(3):
            out += ["", f"## {m.group(3)}", "", "| English | Chinese |", "|---|---|"]
        else:
            english = m.group(1).split("|")[-1]
            out.append(f"| {english} | {m.group(2)} |".replace('\\"', '"'))
    return "\n".join(out).replace("\n\n\n", "\n\n") + "\n"


def main() -> int:
    if "--write" in sys.argv:
        LIST.write_text(reader_list(), encoding="utf-8")
        print(f"wrote {LIST.relative_to(ROOT)}")
        return 0
    hits = bare_labels()
    for h in hits:
        print(f"not translated: {h}")
    stale = not LIST.exists() or LIST.read_text(encoding="utf-8").replace("\r\n", "\n") != reader_list()
    if stale:
        print("docs/chinese_text.md is out of date: run scripts/check_chinese_text.py --write")
    return 1 if hits or stale else 0


sys.exit(main())
