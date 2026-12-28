#!/usr/bin/env python3
"""The last job on GitHub: does this push become the testers' next version, and which number?

  next_release.py number                 prints the number, or nothing when there is no new version
  next_release.py version N game.exe     prints version.json for that game

A version is a GitHub release with the tag playtest-N. Numbers only go up: a bad version is mended by a newer one.
"""
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path
from typing import Callable, NamedTuple

GAME = ["src", "assets", "cmake", "CMakeLists.txt"]  # What the game is made of
TAG = re.compile(r"playtest-([1-9]\d*)")


class Published(NamedTuple):
    number: int
    commit: str


def number_of(tag: str) -> int | None:
    m = TAG.fullmatch(tag)
    return int(m.group(1)) if m else None


def published(listed: list[dict]) -> list[Published]:
    return [Published(n, r["target_commitish"]) for r in listed if not r["draft"] and (n := number_of(r["tag_name"]))]


def drafts(listed: list[dict]) -> list[int]:
    """Left by a job that broke off before both files were in."""
    return [r["id"] for r in listed if r["draft"] and number_of(r["tag_name"])]


def decide(releases: list[Published], tags: list[int], head: str,
           is_before: Callable[[str, str], bool], changed: Callable[[str, str], bool]) -> int | None:
    if releases:
        last = max(releases).commit
        if is_before(head, last) or not changed(last, head):  # The same commit is "before" itself
            return None
    return max([r.number for r in releases] + tags, default=0) + 1


def version_file(number: int, exe: Path) -> str:
    data = exe.read_bytes()
    return json.dumps({"number": number, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})


def run(*command: str) -> str:
    return subprocess.run(command, check=True, capture_output=True, text=True).stdout


def git_is_before(a: str, b: str) -> bool:
    return subprocess.run(["git", "merge-base", "--is-ancestor", a, b], capture_output=True).returncode == 0


def git_changed(a: str, b: str) -> bool:  # Also when the older one is not in this history any more
    return subprocess.run(["git", "diff", "--quiet", a, b, "--", *GAME], capture_output=True).returncode != 0


def main() -> int:
    if sys.argv[1:2] == ["version"] and len(sys.argv) == 4:
        print(version_file(int(sys.argv[2]), Path(sys.argv[3])))
        return 0
    if sys.argv[1:] != ["number"]:
        print(__doc__, file=sys.stderr)
        return 2
    listed, page = [], 1
    while more := json.loads(run("gh", "api", f"repos/{{owner}}/{{repo}}/releases?per_page=100&page={page}")):
        listed += more
        page += 1
    for release in drafts(listed):
        run("gh", "api", "-X", "DELETE", f"repos/{{owner}}/{{repo}}/releases/{release}")
    tags = [n for t in run("git", "tag", "--list", "playtest-*").split() if (n := number_of(t))]
    number = decide(published(listed), tags, run("git", "rev-parse", "HEAD").strip(), git_is_before, git_changed)
    if number:
        print(number)
    return 0


if __name__ == "__main__":
    sys.exit(main())
