# The lag for the break

**Why:** player 1, or the person against the computer, broke first in every match. Real matches decide it first.
Picked by the assistant under "continue work on next part" on 2026-12-23; the owner has not reviewed it yet.

**What the player sees**
- Before a match (against the computer, career included, and with two players on one PC), a card beside the table: roll the white
  off the far cushion and back; the ball that stops nearest the cushion behind you wins.
- A ball is no good if it touches the far cushion other than once, touches a side cushion or a pocket, or leaves its half.
  Both no good, or level within 2 mm: both play again.
- The winner chooses who breaks. A computer that wins breaks at pool and leaves the break-off at snooker.
- `N`, or View / Create on a controller, tosses a coin instead, until the first ball is rolled. An off switch in the settings: then
  the coin always decides.
- Not in practice, training or online (there the first break is drawn at random and then alternates).

**Approaches:** a new phase inside every rule set (rejected: four rule sets and the controller would have to know it); a small
separate screen with its own physics (rejected: nothing of aiming, the computer's cue, sounds or cameras would come with it); a
match of its own with its own rules, before the match (chosen: the controller only picks the rule set).

**How it is built**
- `src/core/lag_rules.*`: the table with two balls, what counts, who wins, and the shot a perfect player would play
  (`IRuleset::onlyShot`), to which the computer adds its usual error.
- One player after the other, not both at once as at a real table: the two balls would need two cues at the same time.
- `src/app/ui/lag_model.*`: the words. The card is the training card; the result is the decision panel.
- Nothing of a lag is saved, recorded or counted. An older unfinished match stays until the first shot of the match itself.
