# Miscues

**Why:** the tip could hit 0.75 of a ball radius from the centre at no cost, which gave far more spin than a real cue.
A real leather tip slips at about half a radius. A mistake now has a cost, and the game says what it was.

**What the player sees**
- The dial shows the circle the tip holds in: green, amber near the edge, red outside. It shrinks from 0.60 R to 0.50 R
  as the cue is drawn back. With Velocity Push-Through the speed is not known yet, so it always shows 0.50 R.
- "The tip will slip" over the dial while the cue is drawn back and the tip is outside. The aim line does not change.
- After a miscue only: a note at the left edge with one line and a small cue ball showing the tip and the circle. An
  ordinary miss explains nothing.
- "Miscues: the tip can slip" in the pause menu, on by default. Off, the tip stays inside the circle.

**How a slip plays:** no luck. The ball leaves slowly, at least about 2 degrees off line, with little spin, and never jumps.
The side it goes to comes from the shot's own numbers, so replays and practice retries repeat it.

**Approaches:** a random chance near the edge (rejected: feels unfair, breaks replays); less spin beyond the edge with no
slip (rejected: nothing to learn from); a fixed limit that depends on power (chosen by the project owner).

**Not in it:** reasons for ordinary misses, chalk, a miscue sound (waits for the new sounds). The computer player stays
inside 0.45 R and never miscues.

Code: `src/core/miscue.*`, `MiscueNote` and `miscueReason` in `src/app/ui/hud_layout.*`. Tests: `[miscue]`.
Source for the limit: https://billiards.colostate.edu/technical_proofs/new/TP_B-8.pdf
