# American 8-ball and the new Chinese table

The owner, 2026-12-28: "refer to ths as the chinese pool table, make american style available for 8 ball as well"
(with a photo of a tournament table), and after the preview picture: "Build, call only the 8".

## The Chinese table
Polished red rails with round corners, a wide silver band, a dark red panel over a gold foot, six gold legs and white
leather pockets that wrap over the corners. It takes the place of the square gold-leg cabinet wherever the Chinese games
are played. Pockets, cushions, cloth and the way balls roll stay as they are. No maker's name, only the game's own plate.

## American 8-ball
The 8-Ball column gets the tile the 9-Ball column has: **Rules: Chinese / American**. Chinese stays the default.

- Table: the blue American one, with its own pocket sizes, as in American 9-ball.
- Only the 8 is called. Lucky pots of your own balls count. Groups, fouls and ball in hand as in the Chinese game.
- A break without a pot and with fewer than 4 balls to a cushion is weak: no foul, but the other player plays on from
  there, has the balls racked and breaks, or has the breaker break again.
- A weak break that is a foul as well keeps the same three choices; playing on is then with the cue ball in hand behind the
  head string. A break that misses the rack leaves nothing to play on from: only the two new racks are offered.
- The 8 on a legal break: it goes back on its spot, and the breaker plays on or breaks again.
- The 8 on a break with a foul: the other player plays on with the cue ball in hand behind the head string, or breaks.
- Any other foul on the break: cue ball in hand behind the head string.
- Everywhere: two players, the computer, ranked, online, practice, continued matches.

## Approaches
- **A rule set of its own on top of the Chinese one (picked).** `AmericanEightBallRules` takes over only the break; every
  other shot is judged by `HeyballRules`. One place for the shared rules, and the Chinese game cannot change by accident.
- A switch inside `HeyballRules`: fewer files, but every rule then asks which game it is.
- Calling every shot, as at American tournaments: slower to play, and the owner chose against it.
