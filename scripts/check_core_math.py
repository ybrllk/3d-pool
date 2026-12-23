#!/usr/bin/env python3
"""Fail if src/core uses a maths function whose last digit depends on the PC.

Online play runs every shot on both PCs, so src/core takes sine, cosine and the rest from
core/det_math.hpp, and shuffles with its own generator, as each standard library has its own way. sqrt, floor, ceil, round, fmod and abs are exact everywhere and stay as they are.
"""
import re
import sys
from pathlib import Path

INEXACT = "sin cos tan asin acos atan atan2 sinh cosh tanh asinh acosh atanh exp exp2 expm1 log log2 log10 log1p pow cbrt hypot tgamma lgamma erf erfc fma"
CALL = re.compile(r"(?<![\w:.])(?<!->)(?:std::|::)?(?:" + "|".join(INEXACT.split()) + r")[fl]?\s*\(|std::(?:shuffle|\w+_distribution|unordered_\w+)|\blong double\b")
TOKENS = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:[^"\\\n]|\\.)*"', re.DOTALL)
OWN = {"det_math.hpp", "det_math.cpp"}
ALLOWED = {("src/core/ai_player.cpp", "erf")}  # The computer's own judgement of a pot; it never plays online


def scan(text: str, name: str) -> list[str]:
    text = TOKENS.sub(lambda m: "\n" * m.group(0).count("\n"), text)
    return [f"{name}:{n}: {line.strip()}" for n, line in enumerate(text.split("\n"), 1) if any((name, m.group(0).split(":")[-1].rstrip("( ")) not in ALLOWED for m in CALL.finditer(line))]


def main() -> int:
    assert scan("x = std::sin(a);", "t") and scan("x = cosf(a);", "t") and scan("std::hypot(a, b)", "t")
    assert scan("a>std::sin(x)", "t") and scan("std::shuffle(a, b, g);", "t")
    assert not scan("x = dm::sin(a); // std::sin(a)", "t") and not scan("std::sqrt(a) + g.exp(a)", "t")
    core = Path(__file__).resolve().parent.parent / "src" / "core"
    files = [f for f in sorted(core.iterdir()) if f.suffix in {".hpp", ".cpp"} and f.name not in OWN]
    hits = [h for f in files for h in scan(f.read_text(encoding="utf-8"), f"src/core/{f.name}")]
    print("\n".join(hits))
    print(f"check_core_math: {len(files)} files, {len(hits)} problem(s)")
    return 1 if hits or not files else 0


if __name__ == "__main__":
    sys.exit(main())
