# Training

**Why:** a new player has nobody to show them how spin, position or the break work, and a regular has nothing to practise
against. Approved by the project owner from a picture of the six screens on 2026-12-23.

**What the player sees**
- A green **Training** button on the home screen. A small "New here?" card shows once, with Start and Skip.
- **Seven lessons**: one instruction each, then the shot. The balls go straight back until it works. Any can be skipped.
- **Twelve drills** as numbered balls with one to three stars, all open from the start. Potting, position and break drills
  give five tries, each a slightly different shot, always the same five so that best scores compare. The run drills go on
  until a miss and count the balls potted.
- The goal is marked on the cloth, the tries are dots. No reason is given after a miss (the owner's rule for ordinary misses).
- The pockets are Standard for everyone. Free practice stays where it is, under Opponent.

**Approaches:** lessons as a video or text (rejected: nothing to do with the hands); drills judged inside each rule set
(rejected: every mode would have to know about training); a neutral rule set plus one judge that reads the shot's record (chosen).
The snooker drills keep the real snooker rules, because the order of the balls is the exercise.

**How it is built**
- `MatchConfig::drill` holds a start position. `makeDrillRuleset` gives `DrillRules` (any ball, no turns, no winner) or, for
  snooker, the snooker rules. `match_controller` knows no exercise.
- `src/core/training.*`: the exercises, their layouts, the judge (`isGood`), and `Session` (tries, run, stars). Layouts are
  worked out from the table's own pockets. Tests search for a shot that solves every one of them.
- `src/app/training/progress.*`: `training.ini`, written and recovered like the career file.
- `src/app/ui/training_model.*` and `training_screen.cpp`: the screen, the card over the table and the result.

**Not in it:** daily challenges, leaderboards, player-made drills, a target line for the run-outs.
