#!/usr/bin/env python3
"""ctest release_check: which push becomes the testers' next version."""
import json
import tempfile
import unittest
from pathlib import Path

from next_release import Published, decide, drafts, published, version_file

OLD, LAST, HEAD = "a" * 40, "b" * 40, "c" * 40
HISTORY = [OLD, LAST, HEAD]


def before(a: str, b: str) -> bool:
    return HISTORY.index(a) <= HISTORY.index(b)


def ask(releases, head=HEAD, tags=(), changed=True):
    return decide(releases, list(tags), head, before, lambda a, b: changed)


class NextRelease(unittest.TestCase):
    def test_the_first_is_1(self):
        self.assertEqual(ask([]), 1)

    def test_one_more_than_the_newest(self):
        self.assertEqual(ask([Published(9, OLD), Published(12, LAST), Published(10, OLD)]), 13)

    def test_numbers_only_go_up_even_when_a_release_was_deleted(self):
        self.assertEqual(ask([Published(12, LAST)], tags=[12, 13]), 14)
        self.assertEqual(ask([], tags=[7]), 8)

    def test_no_second_one_of_the_same_commit(self):
        self.assertIsNone(ask([Published(12, HEAD)]))

    def test_none_of_an_older_commit(self):
        self.assertIsNone(ask([Published(12, LAST)], head=OLD))

    def test_none_when_the_game_is_the_same(self):
        self.assertIsNone(ask([Published(12, LAST)], changed=False))

    def test_reads_only_our_own_public_releases(self):
        listed = [
            {"id": 1, "tag_name": "playtest-3", "draft": False, "target_commitish": LAST},
            {"id": 2, "tag_name": "playtest-4", "draft": True, "target_commitish": HEAD},
            {"id": 3, "tag_name": "v9", "draft": False, "target_commitish": HEAD},
            {"id": 4, "tag_name": "playtest-9b", "draft": False, "target_commitish": HEAD},
            {"id": 5, "tag_name": "notes", "draft": True, "target_commitish": HEAD},
        ]
        self.assertEqual(published(listed), [Published(3, LAST)])
        self.assertEqual(drafts(listed), [2])

    def test_the_file_the_game_and_the_site_read(self):
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "x.exe"
            exe.write_bytes(b"abc")
            self.assertEqual(
                json.loads(version_file(12, exe)),
                {"number": 12, "size": 3, "sha256": "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"},
            )


if __name__ == "__main__":
    unittest.main()
