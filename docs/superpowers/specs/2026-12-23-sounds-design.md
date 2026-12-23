# Sounds

**Why:** the old sounds were fixed clips. A break set off dozens at once, which distorted, and soft and hard hits were
the same sound at two volumes. The project owner heard four samples and chose version D.

**What the player hears**
- Ball on ball: short and sharp when hard, rounder when soft.
- From the same firm shot, the cue is 5.5 dB quieter than the balls, a cushion 7.5 dB and a pocket 4 dB.
- A pocket is a soft drop, then a clunk as the ball settles.
- A hard break adds a low thump from the table. Balls rolling are only just there. Hard hits leave a short echo.

**How**
- `sfx_synth`: recipes for each sound, with no recordings. Impulse from the physics sets loudness and tone.
- `mixer`: 64 voices. A hit plays at its own moment, not on the frame it was noticed. Touching balls are struck in one
  instant, so their sounds run through the rack at 130 m/s. Rolling stops by itself if the game stops sending news.
- `dsp`: the hall echo (0.47 s) and a limiter that turns down 2 ms ahead of a peak, so nothing is cut off.
- `audio_engine`: streams the mixer through Raylib. The two threads share only a queue and atomics.

**Where the targets come from:** notes on a televised snooker match that the owner had written by another AI tool, checked
against public-domain recordings. Its loudness order was used; its exact pitches were not, because the recordings
disagree. No sound is copied from any video.

**Not in it:** a sound of its own for a miscue, menu music, a separate volume for rolling.

Tests: `[audio]`.
