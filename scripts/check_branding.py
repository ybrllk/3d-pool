#!/usr/bin/env python3
"""Fail if text the player can see names a real maker, federation or competitor.

Scans every string literal in src/ (comments and #include lines are ignored). The internal C++
names may keep their history; what is drawn, printed or written to disk may not.
"""
import re
import sys
from pathlib import Path

BANNED = re.compile(
    r"\bjoy\b|joyq8|heyball|hey8all|\bwpa\b|\bwpbsa\b|\bwht\b|\bbca\b|duya|rasson|predator|aramith|simonis|"
    r"strachan|brunswick|diamond (?:table|bill)|pro[- ]cup|shooterspool|virtual pool|poolians|乔氏|独牙",
    re.IGNORECASE,
)
# The old --mode spelling still works as an input alias; it is never shown.
ALLOWED = {("src/app/launch_options.cpp", "heyball")}
STRING = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
# Comments, or a string/char literal to step over, so "//" inside a string is not a comment
TOKENS = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)+\'', re.DOTALL)


def strip_comments(text: str) -> str:
    def keep(m: re.Match) -> str:
        t = m.group(0)
        return "\n" * t.count("\n") if t.startswith("/") else t

    return TOKENS.sub(keep, text)


def scan(text: str, name: str) -> list[str]:
    hits = []
    for number, line in enumerate(strip_comments(text).split("\n"), 1):
        if line.lstrip().startswith("#include"):
            continue
        for m in STRING.finditer(line):
            if BANNED.search(m.group(1)) and (name, m.group(1)) not in ALLOWED:
                hits.append(f"{name}:{number}: \"{m.group(1)}\"")
    return hits


def main() -> int:
    # The check must be able to fail, or a green run means nothing
    assert scan('f("JOY Q8"); // x', "t") and scan('f("http://a WPA rules");', "t")
    assert not scan('// "JOY"\n#include "core/heyball_rules.hpp"\nf("joystick, enjoy");', "t")

    root = Path(__file__).resolve().parent.parent
    files = sorted(p for p in (root / "src").rglob("*") if p.suffix in {".cpp", ".hpp"})
    if not files:
        print("check_branding: no sources found", file=sys.stderr)
        return 1
    hits = [h for p in files for h in scan(p.read_text(encoding="utf-8"), p.relative_to(root).as_posix())]
    # The player's guide is all player-visible
    guides = sorted((root / "docs").glob("MANUAL*.md"))
    for p in guides:
        for number, line in enumerate(p.read_text(encoding="utf-8").split("\n"), 1):
            if BANNED.search(line):
                hits.append(f"{p.relative_to(root).as_posix()}:{number}: {line.strip()}")
    files += guides
    for h in hits:
        print(h)
    print(f"check_branding: {len(files)} files, {len(hits)} problem(s)")
    return 1 if hits else 0


if __name__ == "__main__":
    sys.exit(main())
