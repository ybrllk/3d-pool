# Match moments

**Why:** winning felt flat. A rack or match ended in a small box with the score and a button.
Approved by the project owner on 2026-12-23 ("build match moments"), from a written proposal and without a mock-up.

**What the player sees**
- **The winning shot again:** when a person wins a rack with a pot, it plays once more at half speed from beside the pocket,
  then the result shows. One press skips it, and a setting turns it off. Not after the computer wins, a foul or a concession.
- **A match result:** the score, then balls potted, pot success, best run (highest break in snooker), fouls and breaks for each player.
- **Big moments:** "Break and run", "Table cleared" and "9 on the break" at the end of a rack; snooker breaks of 50, 100 and
  147 as they happen. Chinese 9-ball already names its racks (大金, 小金, 普胜), so nothing is added there.
- **Match point:** a sign on the player who needs one more rack, or "Deciding rack" when both do.
- **Records:** best run, highest break, matches won and racks cleared, against the computer only, in `records.ini`. Shown in
  the pause drawer, and called out on the result when beaten.
- No reasons for ordinary misses, and no new sounds (both the owner's decisions).

**Approaches:** statistics inside the rules (rejected: they change no decision, and the computer copies the rules state for
every shot it considers); reading them back from the replay (rejected: it holds one shot); a watcher in the app that follows the
match, as the career's does (chosen: the career's own watcher now follows either seat and serves both).

**How it is built**
- `src/app/moments/`: `match_stats.*` (both players, rack moments, snooker marks), `winning_shot.*` (which part of the recording
  to play and from where), `records.*` (the file). All without Raylib and unit-tested.
- `MatchController::atMatchPoint()` asks the rule set what a plain rack is worth, so it knows no mode.
- "Table cleared" means the winner potted at least 7 balls in the visit that won the rack; "Break and run" that the visit began
  with their own break.
