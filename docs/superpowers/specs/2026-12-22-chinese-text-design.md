# Chinese text: design

Status: approved by the user on 22 December 2026 ("approve with douyin sans"), after seeing five fonts and eight screens.

## Why
The game is to be sold on Steam, and its default game is Chinese 8-ball. Chinese players should be able to play all of it
in Chinese.

## What the player gets
- A 中文 / English button on the home screen and in the pause menu. It switches at once and is remembered.
- First start: Chinese when the system is set to Chinese, otherwise English.
- Everything they can read is translated: home, match bar, prompts, fouls, results, controls, settings, career, tooltips,
  the F3 readout and the start-up error. Computer output (`--help`, logs, settings file) stays English.
- Billiards wording, not word for word: 中式八球, 九球, 斯诺克, 犯规, 自由球, 开球, 推球.
- Career rivals, stages, cloths and cues have Chinese names.
- "Black Eight" stays as it is in both languages. English wording does not change.

## Fonts
- Titles, names and big buttons: Douyin Sans Bold (the user's pick). Small text: Noto Sans SC Medium. Both are SIL OFL 1.1.
- 大金 / 小金 / 普胜 move to Douyin Sans too, so one screen does not mix two heavy fonts.
- Only the characters the game uses are embedded. The cut-down files carry their own family names, because the OFL does
  not let a changed font keep a reserved name ("Douyin").
- Chinese glyphs are only loaded while Chinese is on, so English players pay no memory for them.

## Approaches considered
1. **The rules report what happened as data, and each language writes its own sentence (chosen).** More work once; also what
   online play between two languages needs.
2. Search and replace in finished English sentences. Quick (the preview did this), but any reworded sentence silently
   turns back into English.
3. A second copy of every screen. Doubles all later UI work.

## Not now
Traditional Chinese, other languages, Chinese on the Steam page, a Chinese name for the game.

## Guards
- A label without a translation does not compile. Sentences with values are tested in both languages, for every rule event.
- A test fails when a character is missing from the embedded fonts.
- English is compared with the version before this change over whole matches: every banner and foul must be identical.
- I write the Chinese; a player who reads Chinese should check it before Steam. `docs/chinese_text.md` lists all of it
  next to the English, and a test keeps that list current.
