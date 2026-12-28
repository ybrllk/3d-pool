#!/usr/bin/env python3
"""The site's fonts, in public/fonts, from the game's (assets/fonts) and from the two full Chinese ones cut to what the pages say.

  python3 fonts.py --title DouyinSansBold.ttf --text NotoSansSC-Medium.ttf   (where to get them: scripts/subset_fonts.py)

Writes the characters they hold to test/fonts.txt; the tests compare that with public/js/words.js.
"""
import argparse
import re
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

SITE = Path(__file__).resolve().parent
GAME = SITE.parent / "assets/fonts"


def save(font: TTFont, name: str) -> None:
    font.flavor = "woff2"
    font.save(SITE / "public/fonts" / f"{name}.woff2")


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--title", required=True)
    p.add_argument("--text", required=True)
    args = p.parse_args()
    said = (SITE / "public/js/words.js").read_text("utf-8") + (SITE / "worker/release.js").read_text("utf-8")
    chars = "".join(sorted(set(re.findall(r"[\u2e80-\uffef]", said))))
    for path, name in ((args.title, "title-zh"), (args.text, "text-zh")):
        font = TTFont(path)
        for table in ("GSUB", "GPOS", "GDEF", "BASE"):  # Not needed, and damaged in Douyin Sans
            if table in font:
                del font[table]
        if "fvar" in font:
            instancer.instantiateVariableFont(font, {"wght": 500}, inplace=True)
        missing = set(chars) - {chr(c) for c in font.getBestCmap()}
        if missing:
            raise SystemExit(f"{path} lacks {''.join(sorted(missing))}")
        cutter = subset.Subsetter(subset.Options(layout_features=[], hinting=False))
        cutter.populate(text=chars)
        cutter.subset(font)
        save(font, name)
    for game, name in (("BowlbyOne-Regular", "title"), ("Rubik-Medium", "text"), ("Rubik-Black", "heavy")):
        save(TTFont(GAME / f"{game}.ttf"), name)
    (SITE / "test/fonts.txt").write_text(chars + "\n", "utf-8")


if __name__ == "__main__":
    main()
