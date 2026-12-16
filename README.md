# Classic Snooker Club 3D (WPBSA Competition Edition)

A lightweight, native C++20 / OpenGL 3.3 3D Snooker simulator built to run smoothly on low-spec / integrated-GPU Windows PCs while faithfully modeling **WPBSA international competition dimensions, physics, and tournament rules**.

## Key Features
- **Official WPBSA 12ft Dimensions:** `3569 × 1778 mm` playing slate, `52.5 mm` / `142 g` balls, official Baulk line (`737 mm`), "D" (`292 mm` radius), all 6 official spots, and curved match pocket knuckles (`86 mm` corner / `89 mm` middle).
- **1000 Hz Deterministic Physics:** 3D spin (screw, stun, follow, running/check side), exact sliding-to-rolling transition, cut-induced & spin-induced throw, cue squirt, swerve on elevated cues, auto cue-elevation clearance over cushions and blocking balls, and zero tunneling on full-power break shots.
- **Full WPBSA Tournament Rules:** 15 reds + 6 colors, exact foul scoring (4–7 pts), **Touching Ball**, **Free Ball** (analytical line-of-sight snooker detection), **Foul & a Miss** (exact pre-shot ball-position restore + 3-consecutive-misses forfeit when un-snookered), **Re-spotted Black**, and official color respot tie-breaking.
- **Game Modes (V1):**
  - **Solo Practice:** Standard 15-Red rack, Line-Up Century Drill, Colors Clearance Drill, Undo (`Z`), Retry (`R`), and Free Ball Placement (`M`).
  - **Local 2-Player (Pass & Play):** Best of 1 / 3 / 5 / 7 frames, custom player names, Concede Frame, and WPBSA referee decision prompts.
- **Mouse & Laptop Touchpad Friendly Controls:**
  - **Pull-back & Push-forward velocity stroke:** Hold **Left-Click** (mouse) OR press **Space** to toggle Stroke Mode (touchpad — no button-holding needed). **Right-Click / Esc** cancels.
  - **Live micro-adjustments (even during pull-back):** **Scroll Wheel** (or two-finger touchpad scroll) and **`←` / `→` Arrow keys** micro-adjust aim; **`↑` / `↓` Arrows** and **`Shift` + Scroll** adjust cue elevation.
  - **Aim-Locked by default**, with optional **Pro Free-Stroke** toggle and **Stroke Sensitivity** slider in Settings.
  - **Aiming Assistance presets:** Full Assist (ghost ball + direction lines), Amateur (short cue line), and Pro (no line).
  - **Core 3-Camera Suite:** `[1]` Cue Aim POV (steady during shots), `[2]` Free 3D Orbit, `[3]` Overhead Full-Table.

## Building

### Linux (Native + Catch2 Unit Tests)
```bash
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux --parallel
ctest --test-dir build-linux --output-on-failure
```

### Windows `.exe` Cross-Compile from Linux (MinGW-w64)
```bash
cmake -S . -B build-win -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-win --parallel
# Output: build-win/snooker.exe (standalone single-file Windows executable)
```

### Windows Native (MSVC / Visual Studio)
```powershell
cmake -S . -B build-win -DCMAKE_BUILD_TYPE=Release
cmake --build build-win --config Release --parallel
ctest --test-dir build-win -C Release --output-on-failure
```
