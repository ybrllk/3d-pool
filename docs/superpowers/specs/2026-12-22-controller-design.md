# Controller support and user manual

Approved by the user on 2026-12-22 ("yea build this layout, include user manual as well"), and built. Only a scripted controller has been
used so far; the feel still needs a person with a real one.

**Why:** play from the sofa and on handhelds, and be able to say "controller support" on the Steam page.

## Layout (the user's own, PlayStation / Xbox names)

| Control | What it does |
|---|---|
| Right stick | Aim; moves the cue ball in hand |
| Left stick | Camera height (up/down) and zoom (left/right); in the free view, round the table |
| L2 / LT | Pull the cue back: how far is how hard |
| R2 / RT | Push the cue through |
| ✕ / A | Confirm; also shoots while L2 is held |
| ○ / B | Cancel or go back |
| □ / X | Called pocket, or push-out |
| △ / Y | Camera view |
| Hold L1 / LB | Precise aim (0.15x) |
| Hold R1 / RB + right stick | Spin |
| D-pad | Tiny aim nudges; raise and lower the cue |
| Options / Menu | Pause |

- Power locks as R2 starts to move. Letting go of L2 without R2 cancels.
- Pull-Back & Release: power is how far L2 was pulled. Velocity Push-Through: how fast R2 is squeezed.
  A has no speed, so it always plays the pulled-back power.
- On/off triggers draw the cue back gradually while held.
- Every menu works without a mouse. Hints follow the device last touched, in both languages.
- Unplugging the controller in use pauses the match. Two players may share one or use one each.
- Manual: a controller page in the Controls sheet and a written guide in English and Chinese.

## My calls where the layout said nothing

- Create / View button: +30 s when the shot clock offers it, retry in practice, else the instant replay.
- □ / X in practice undoes the last shot when there is no pocket to call.
- Hold R1 and click the right stick: spin back to the centre. Hold L1 with the left stick: zoom in the free view.
- The settings get one new slider, the stick's aim speed.

## Left out

Vibration (raylib has none on PC) and changing buttons in the game (Steam does it).

## Approaches

1. Pull and push the right stick (first proposal). 2. **The user's: triggers for the cue, right stick
free to aim.** 3. Trigger and button: covered by A while L2 is held.

## How

- `src/app/input/gamepad.*` is pure and tested: raw pad state in, meaning out. `pad_reader.*` is the
  only file that asks the library for pads.
- `StrokeController` gets analog aim, spin and the two triggers; the shots themselves do not change.
- Symbols are glyphs in the font atlas (private-use codes), so any label can hold one.
- The E2E suite feeds a scripted pad through the same path a real one takes.

## What to watch

A trigger still held when the turn comes back; a stick that drifts at rest; a pad the system knows
but cannot map; hiding the cursor must not look like a mouse move; a pad unplugged mid-stroke; A on a
panel must press only the focused button; arrow keys must not reach the screen under the Controls sheet.
