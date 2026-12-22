# Chinese text: plan

Goal: the whole game in Simplified Chinese, switchable at any time. Spec: `docs/superpowers/specs/2026-12-22-chinese-text-design.md`.
Built inline, one local commit per task. Nothing is pushed before the user has seen pictures and agreed.

Constraints: `src/core` stays pure and holds no player-facing sentences; English output unchanged; GCC `-Wall -Wextra
-Wpedantic` and MSVC `/W4` clean; C++20; no real maker names in player text.

## Tasks
- [ ] **1. Rules report data.** New `src/core/messages.hpp`: `FoulCode`/`FoulCause{code,arg}`, `BallOnKind`/`BallOn{kind,value}`,
  `NoticeId`/`Notice{id,player,foul,on,a,b,...}`. `RulesState::statusBanner` becomes `notice`, `FoulRecord::reason` becomes
  `cause`, `IRuleset::ballOnLabel()` becomes `ballOn()`. `MatchConfig::playerNames` goes; the app names players.
  New `src/app/text/match_text.*` writes the sentences: `foulText`, `ballOnText`, `noticeText`.
  Check: a dump of every banner, foul and ball-on over many AI matches in all modes is identical to the old build's.
- [ ] **2. Text table.** `src/app/text/strings.hpp`: `tr(Key)`, `trf(Key, {values})`; `Key` has a consteval constructor that
  looks the English up, so an unknown label stops the build. `src/app/text/language.*`: `Language`, `setLanguage`,
  `systemLanguage`. Chinese for every notice, foul and ball-on. Tests: every `NoticeId` and `FoulCode` in Chinese contains
  no English words; `{n}` placeholders match in both languages.
- [ ] **3. Fonts.** `scripts/subset_fonts.py` cuts both fonts to the characters in the table and writes `fonts_charset.hpp`;
  `imgui_raylib` merges them when Chinese is on and rebuilds on a switch. Test: every character in the table is covered.
- [ ] **4. Screens.** Every label through `tr`; the language button on home and pause; `ui.language` in the settings file;
  `--lang en|zh`. The names of the players follow a switch in the middle of a match.
- [ ] **5. Checks and docs.** Full app run in both languages, preview pictures, Windows cross build, soak, physics-reviewer on
  the core change, `docs/chinese_text.md`, README, PROJECT, TEST_INFRA. Show pictures; ask before pushing.

## Easy to get wrong
- Switching language while a banner, toast or decision panel is up: it must be rewritten, not left half and half.
- A window narrower than 1280: Chinese must fit its buttons.
- A damaged or unknown `ui.language` value: fall back to the system's language.
- Labels that share an English word but not a Chinese one ("Win" as a goal and as a rack result).
- A settings file from before this change: no language in it, so the system decides.
