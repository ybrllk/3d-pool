# The computer opponent, seen playing

**Why:** in every match against the computer the white simply started to move, about a second after its turn began.
Approved by the project owner from a mock-up on 2026-12-23 ("Build the opponent").

**What the player sees**
- The computer studies the table, then its cue comes out, lines up, takes practice strokes, draws back and hits. The dial
  shows its spin and power. Space (A on a controller) skips the wait.
- No aim line on its turn. In the cue view the camera goes to the side of its shot; every other view stays as it is.
- Easy shots are quicker than hard ones: about 2 to 4 s for the fastest rivals, 4 to 8 s for the slowest.
- Medium and up, and rivals close to Medium, use side spin for position, jump over a ball when every direct shot is blocked (not in snooker, where a jump
  is a foul), and call push-outs in American 9-ball. Easy does none of these.
- Rivals move by style: an attacker takes one quick practice stroke, a safety player three slow ones.

**Approaches:** an animation in the app after the shot is chosen (rejected: the shot clock and the match would not know about
it); a scripted hand on the player's own stroke controller (rejected: it would inherit the player's settings and input);
a timeline in the core that the match runs and the app draws (chosen).

**How it is built**
- `src/core/ai_stroke.*`: one turn as a timeline (study, approach, practice, backswing, hold, strike) and the cue's distance
  from the ball at any moment. `MatchController::aiTurn()` reports it, `skipAIWait()` cuts it short.
- `AIPlayer::plan` returns the shot, the called pocket, whether it is a push-out and how easy it is. The cue is shown on the
  line that is really played, error included.
- Strength: each level is measured against the player from before this change.

**Not in it:** a figure behind the cue, voices, a different cue per rival.
