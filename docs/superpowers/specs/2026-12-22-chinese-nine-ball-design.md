# Chinese 9-Ball: design

Status: approved by the user on 22 December 2026, and built (see `docs/superpowers/plans/2026-12-22-chinese-nine-ball.md`).

## Why
Chinese players should recognise the tournament game they watch: 大金, 小金 and 普胜 points, and a break that
matters. American 9-ball stays for everyone else.

Source: rules of the Hengqin Open, 3 November 2026
(<https://www.taiqiuhq.com/NewsDetail/9201532.html>, appendix, chapter 2). Older English version:
<https://alison-chang.com/duya-legends-tour-golden-nine-standard-rules/>. Where they differ, the 2026 text wins.
Neither organiser's name may appear in the game.

## Decided by the user
- One 9-Ball entry on the home screen with a choice of American or Chinese rules.
- A match is first to a target score, not a set number of racks.
- A foul point can win the match, at once, even in the middle of a rack.
- The full tournament break rule.
- The rest of the plan shown in the conversation ("Plan looks right").

## Not included
Match timer, age and gender handicap, deliberate-foul penalty, opening lag, Chinese 9-ball in the career, a full
Chinese translation (that comes next), any change to American 9-ball or to how balls move.

## The rules

**Rack.** 1 at the front, 9 in the middle and on the spot, 2 at the back, the rest random. (American racks keep the
1 on the spot, as now.)

**Break.** The white starts behind the head line and at least 420 mm from both side cushions; that box is drawn on
the cloth while placing. The 1 must be hit first. Judged in this order:

| What happened | Result |
|---|---|
| White misses every ball | Foul. Opponent picks who re-breaks |
| Wrong ball first, white potted or off the table | Foul. Ball in hand anywhere |
| Fewer than 4 balls reach a cushion (a potted ball counts as one) | Foul. Opponent takes ball in hand, or picks who re-breaks |
| Fewer than 3 crossings of the head line | Weak break, no foul point. Four choices: I play on, they play on, I re-break, they re-break |
| Otherwise | Legal break |

Crossings: each ball that gets at least half over the head line counts once, and each potted ball counts once more.

**Shots.** Lowest ball first, then a pot or a cushion. No calling and no push-out. A foul gives ball in hand anywhere.
The 9 goes back on its spot after a foul or if it leaves the table; other balls stay off.

**Points.**

| Result | Points | When |
|---|---|---|
| 大金 | 10 | Legal break with a pot, then the breaker clears the table in the same visit |
| 小金 | 7 | 9 potted on a legal break |
| 小金 | 7 | Breaker pots on a legal break, then pots the 9 early by combination in the same visit |
| 小金 | 7 | A visit after the break starts with the 1 and 9 on the table and clears it |
| 普胜 | 4 | Any other win |
| Foul | 1 to the opponent | First and second foul by a player in the rack |
| Third foul | 2 to the opponent | Fouls are counted over the whole rack, not in a row. The rack ends and the opponent wins it |

"Clears" means the 9 was the ball to hit when it dropped. "Early" means a lower ball was hit first.
Conceding a rack gives the opponent 7 if the 1 is still up, otherwise 4.

**Match.** First to 20, 30, 50 or 100 (starts on 30). It ends the moment a player reaches the target. The winner of a
rack breaks the next one. Restarting a rack puts the points back to where that rack began.

**Shot clock.** The existing optional 45-second clock. Running out is an ordinary foul.

### Where the rulebook is unclear (our reading)
- A ball that crosses the head line and comes back counts once, not twice.
- A potted ball counts towards the 4 cushions.
- 9 potted on a weak break: it goes back on its spot before the choice.
- After a weak break played on, 大金 is gone, but the 7-point clearance is still possible.
- Re-breaks keep the fouls and points already given in that rack.
- The clock running out before the break is struck: one foul point, and the other player breaks the standing rack from
  the box. (Ball in hand anywhere would mean nothing while the rack is still up.) Found while building.

## What the player sees
- **Home:** with 9-Ball chosen, a fifth button, "Rules", switches American and Chinese. In Chinese the Match button
  shows "First to 30". The rules choice is remembered between launches.
- **Match bar:** total points by each name, fouls in this rack below it, "First to 30" in the match line.
- **Weak break:** a panel with the reason ("2 of 3") and the choices.
- **End of a rack:** a large 大金 / 小金 / 普胜 with its points, a small English name (Big Gold, Small Gold, Win) and
  the match score. Third foul and concede say so instead.
- **Practice:** no points or opponent. It names a 大金 or 小金 when you make one. A weak break simply plays on.
- **Chinese characters:** the fonts have none, so the five needed (大 小 金 普 胜) are added from an open-licence font.

## The computer player
Same rules and the same choices. After a weak break it plays on if it has a decent pot, otherwise it re-breaks;
after a second weak break in a rack it always plays on, so re-breaks can't go round for ever. It takes an early 9
when that wins the match or a clearance is unlikely, and plays on for the 10 when it is likely.

## Approaches
1. **A rule set of its own beside American 9-ball, sharing the common parts (chosen).** American 9-ball can't be
   broken by it, and each set stays readable. Cost: a few places that ask "is this 9-ball?" must accept both.
2. **One 9-ball rule set with a Chinese switch.** Less to add, but nearly every rule differs, so it would be full of
   exceptions and every change would risk American 9-ball.
3. **Only change the scoring on top of American rules.** Quickest, but the break, fouls and push-out would be wrong,
   and the tournament rules are the point.

## How it fits the code
- New `ChineseNineBallRules` behind `IRuleset`, with its own `GameRulesetType`. The home screen still has three
  columns; its 9-ball rules choice picks the type when a match starts.
- `match_controller` must not name a mode. The rule set answers general questions instead: does it score by points,
  points earned so far this rack, who breaks next, what a concede is worth. The controller adds up totals and ends
  the match at the target.
- A new decision phase carries which of the break choices are allowed.
- `ShotTelemetry` records which balls crossed the head line, without allocating. It only watches: ball movement and
  replays must stay identical.
- The break box is a width in `TableSpec`, zero for the other modes.
- `--mode 9ball-cn` for automated runs, plus a new preview picture.

## Done when
- Each row of the tables above has a test, and each unclear case has one too.
- American 9-ball, 8-ball and snooker tests pass unchanged, and a recorded shot replays identically.
- Computer v computer matches finish at all three levels, with no endless re-breaks. The break pass rate with the new
  rack is measured again and reported.
- Physics review, Linux and Windows builds, app run and long-run checks pass.
- The user has seen pictures and approved before any push.

## Left to the builder
Exact layout of the fifth button and the rack-end panel in the current style, how the computer estimates a clearance,
names in code, file split.
