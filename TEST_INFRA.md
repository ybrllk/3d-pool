# Test Infrastructure & Verification Plan — `3d-pool`

This document defines the requirement-driven, opaque-box, 4-tier automated E2E testing architecture, headless AI soak tester, `xvfb-run` Mesa OpenGL E2E & visual preview runner, and Windows standalone executable verification pipeline for **`3d-pool`** (Tournament-Grade JOY Q8 3D Billiards Upgrade).

All test cases and verification checks are derived strictly from `ORIGINAL_REQUEST.md` and `PROJECT.md` (§ Feature Inventory & § Interface Contracts), independent of internal implementation details.

---

## 1. Complete Feature Inventory Mapping (21 / 21 Features)

Every feature in `PROJECT.md § Feature Inventory` is mapped to explicit automated verification targets:

| # | Feature | Primary Verification Targets | Assertions / Checks |
|---|---|---|---|
| 1 | Fixed-timestep physics + interpolation (`1/240s`, `dt <= 0.05s`, `pos` lerp & `Quat` slerp) | `e2e_tier1_features`, `e2e_tier2_boundaries`, `e2e_tier3_combinations`, `scripts/run_e2e.py` | `kFixedDt == 1/240s`; 60/120/144 Hz stepping determinism; `interpolate(prev, curr, alpha)` midpoint & unit-quaternion invariants; `fixed_steps_total >= 60` in GL E2E |
| 2 | Swept TOI CCD & zero overlap | `e2e_tier1_features`, `e2e_tier2_boundaries`, `pool_soak_test` | Zero ball tunneling at extreme break (`12 m/s`); zero permanent pair overlap (`dist >= 2R - eps`); finite `NaN/Inf`-free states |
| 3 | Realistic billiard physics & full English | `e2e_tier1_features`, `e2e_tier2_boundaries`, `e2e_tier3_combinations` | Ball-ball restitution (`~0.94–0.96`), rail rebound (`~0.78–0.85`), follow rolls forward, draw pulls backward, side English alters rail rebound angle, elevated massé swerves |
| 4 | Rounded JOY Q8 pocket jaws (`85 mm` corner / `82 mm` side) | `e2e_tier1_features`, `e2e_tier2_boundaries`, `e2e_tier3_combinations`, `scripts/run_e2e.py` (`03_rounded_pocket.png`) | `throatWalls()` & `pocketBackArcs()` present; straight center-line shot pockets cleanly; severe off-center jaw clip rattles/rejects without rail tunneling; preview PNG non-blank |
| 5 | Sleep guards, `35s` timeout & zero hot-path allocs | `e2e_tier1_features`, `e2e_tier2_boundaries`, `pool_soak_test`, `scripts/run_e2e.py` | Micro-tap settles cleanly (`isAtRest`); `ShotTelemetry::reset()` preserves capacity; `simulatedSeconds <= 35s`; zero stuck balls in multi-rack soak; frame-pacing p95/max bounds |
| 6 | Chinese 9-ft table: exact proportions & 6 gold legs | `e2e_tier1_features`, `scripts/run_e2e.py` (`01_hero_chinese8.png`, `02_gold_legs.png`) | `TableSpec::joyQ8Heyball()` dims (`2.540×1.260 m` play, `2.820×1.540×0.850 m` outer, `isJoyQ8 == true`); visual preview captures & non-blank pixel variance checks |
| 7 | Red rails, silver band, red panel & nameplates | `scripts/run_e2e.py` (`01_hero_chinese8.png`, `02_gold_legs.png`) | Rendered JOY Q8 cabinet, rails, trim & nameplate previews pass valid PNG + non-blank variance + zero GL/shader errors |
| 8 | Leather pocket hoods, woven nets & wire runners | `scripts/run_e2e.py` (`03_rounded_pocket.png`) | Close-up rounded pocket preview PNG renders cleanly with zero shader errors and non-blank geometry |
| 9 | Tournament green cloth & mode-aware markings | `e2e_tier1_features`, `scripts/run_e2e.py` (`07_overhead_tactical.png`, `09_snooker.png`, `10_snooker_overhead.png`) | `headStringZ == +0.635`, `footSpotZ == -0.635`, Snooker D/baulk/spots geometry checks; overhead cloth preview PNGs |
| 10 | Arena lighting, PBR clearcoat balls & `Low/Med/High/Ultra` presets | `scripts/run_e2e.py` (`01_hero_chinese8.png`, `11_ultra_hdr_bloom.png`, `--e2e-suite`) | Zero GL/shader errors across `high` and `ultra` HDR bloom presets; rich color-bucket & luminance variance in rendered PNGs |
| 11 | Framerate-independent 4-mode damped camera (`1–4`) | `scripts/run_e2e.py` (`--e2e-suite` `camera_checks`, previews `04`–`07`) | Automated `--e2e-suite` verifies 4 camera modes + damped orbit progression (`camera_checks`); previews for Cue POV, Side-Rail Elevated, Free Orbit, Top-Down Overhead |
| 12 | Precision controls, dual stroke, touchpad & controller | `e2e_tier1_features`, `e2e_tier2_boundaries`, `test_gamepad.cpp`, `scripts/run_e2e.py` (`--e2e-suite` `shot_checks`, the `controller` stage in `mode_checks`, `04_cue_pov.png`) | `ShotInput` micro-yaw, micro-speed, and clamped spin contracts; live GUI shot displacement & turn transition (`shot_checks`) |
| 13 | Aim assist (`Full/Short/Pro`) & Spin Dial (miscue circle `0.60–0.50R`) | `e2e_tier1_features`, `e2e_tier2_boundaries`, `scripts/run_e2e.py` (`04_cue_pov.png`) | `computeAimPreview` ghost-ball hit detection, object path & cue tangent orthogonality; `0.75R` radial spin clamping without miscue explosion |
| 14 | WPA Heyball (Default Mode) | `e2e_tier1_features`, `e2e_tier2_boundaries`, `e2e_tier3_combinations`, `e2e_tier4_workloads`, `pool_soak_test`, `scripts/run_e2e.py` | 57.15 mm 15-ball rack (8-ball center, solid+stripe corners), 4-rail-or-pot break, open table after break, fluke allowed, called pocket on the 8 (wrong or uncalled pocket loses), early 8-ball loss, scratch BIH, 45s shot clock + 30s extension |
| 15 | 9-Ball Mode | `e2e_tier1_features`, `e2e_tier2_boundaries`, `e2e_tier3_combinations`, `e2e_tier4_workloads`, `pool_soak_test`, `scripts/run_e2e.py` (`08_nineball_rack.png`) | 57.15 mm 9-ball diamond (1 apex, 9 center), lowest-ball-first, early legal 9-ball win, Push-Out after legal break, 3-consecutive-fouls loss |
| 16 | Snooker Mode (full-size 12-ft table; the core still knows the 9-ft one for matches saved on it) | `e2e_tier1_features`, `e2e_tier2_boundaries`, `e2e_tier3_combinations`, `e2e_tier4_workloads`, `pool_soak_test`, `scripts/run_e2e.py` (`09_snooker.png`, `10_snooker_overhead.png`) | 52.5 mm 15 reds + 6 colors, red-color alternation, auto color respot, clearance order, 4–7 pt fouls, break counter, JOY Q8 default + 12-ft WPBSA toggle |
| 17 | Play Modes (2P / vs. AI Easy-Med-Pro / Free Practice) | `e2e_tier1_features`, `e2e_tier3_combinations`, `e2e_tier4_workloads`, `pool_soak_test` | Local 2P turn rotation, deterministic seeded AI across Easy/Medium/Pro in all 3 modes, Free Practice undo/retry/free-ball-move |
| 18 | Borderless Fullscreen & resize integrity | `scripts/run_e2e.py` (`--e2e-suite` at `1440x900` & `1280x720`) | `viewport_checks` and `fullscreen_checks` verified at both desktop (`1440×900`) and laptop (`1280×720`) viewports |
| 19 | Broadcast HUD, Instant Shot Replay & Settings Drawer | `e2e_tier1_features`, `e2e_tier3_combinations`, `e2e_tier4_workloads`, `scripts/run_e2e.py` (`04_cue_pov.png`, `08_nineball_rack.png`, `09_snooker.png`) | Replay recorder captures & replays shot keyframes/events; mode switches (`mode_checks`); HUD visible & non-corrupted across all 3 modes |
| 20 | Procedural velocity-scaled SFX & `--no-audio` safety | `e2e_tier1_features`, `scripts/run_e2e.py` | Physics emits velocity-scaled `ImpactEvent` impulses (`CueStrike`, `BallBall`, `BallCushion`, `BallJaw`, `BallPocketed`); `--no-audio` headless execution exits 0 cleanly |
| 21 | Automated test suite, `3d-pool.exe` & visual previews | `tests/e2e/*`, `scripts/run_e2e.py`, `scripts/run_all_tests.sh` | Unified runner orchestrates Linux build, Catch2 unit + E2E Tiers 1–4, `pool_soak_test`, dual-viewport GL E2E, MinGW `3d-pool.exe` + `objdump -p` DLL check, and preview PNG gallery |

---

## 2. Test Architecture

```
tests/e2e/
  e2e_tests.cmake          # Optional CMake include (-DPOOL_BUILD_E2E_TESTS=ON), progressive M1/M2 gating
  tier1_features.cpp       # Target: e2e_tier1_features     (Catch2, Category-Partition happy paths)
  tier2_boundaries.cpp     # Target: e2e_tier2_boundaries   (Catch2, Boundary Value Analysis & corner cases)
  tier3_combinations.cpp   # Target: e2e_tier3_combinations (Catch2, Cross-Feature Pairwise interactions)
  tier4_workloads.cpp      # Target: e2e_tier4_workloads    (Catch2, Full Tournament/Match multi-shot workloads)
  soak_tester.cpp          # Target: pool_soak_test         (Standalone headless AI-vs-AI multi-rack soak binary)

scripts/
  run_e2e.py               # Headless xvfb-run Mesa GL E2E (1440x900 & 1280x720), telemetry audit, preview PNG capture & stdlib validator
  run_all_tests.sh         # Single-command runner: Linux build -> CTest -> Soak -> GL E2E -> optional --windows & --previews
```

### Progressive CMake Gating (`tests/e2e/e2e_tests.cmake`)
- Guards cross-compilation (`if(CMAKE_CROSSCOMPILING) return() endif()`) and honors `option(POOL_BUILD_E2E_TESTS ... ON)`.
- Auto-detects core static library target (`pool_core` preferred, fallback `snooker_core`).
- Detects **M1** contract readiness (`types.hpp` has `joyQ8Heyball`, `physics_solver.hpp` has `kFixedDt`) and **M2** contract readiness (`EXISTS` on `ruleset.hpp`, `heyball_rules.hpp`, `nineball_rules.hpp`, `snooker_rules.hpp`, `ai_player.hpp`, `replay_recorder.hpp`, `match_controller.hpp`).
- Registers all 5 targets cleanly:
  - `e2e_tier1_features`, `e2e_tier2_boundaries`, `e2e_tier3_combinations` build as soon as M1 + `Catch2::Catch2WithMain` are present (with `E2E_HAS_M2=0` enabling all M1 physics/geometry/spin/pocket/interpolation suites immediately, and `E2E_HAS_M2=1` activating full ruleset/AI/replay/shot-clock suites automatically when M2 lands).
  - `e2e_tier4_workloads` builds automatically once M1 + M2 + `Catch2::Catch2WithMain` are present.
  - `pool_soak_test` builds automatically once M1 + M2 are present (links core library only; zero Catch2 dependency).
- Registers every target with CTest using clear labels (`e2e`, `tier1`..`tier4`, `soak`) and generous timeouts.

---

## 3. Four-Tier Coverage Thresholds

### Tier 1 — Feature Coverage (`e2e_tier1_features`, Category-Partition)
- **Threshold:** `>= 5` isolated happy-path test cases per major feature area:
  1. **JOY Q8 Geometry & Specs** (`>= 5` tests): `joyQ8Heyball`, `joyQ8NineBall`, `joyQ8Snooker`, `wpbsa12ftSnooker` dimensions/radii/masses/pocket widths, 6 rails & 12 knuckles & throat walls & back-arcs, 15-ball Heyball rack (8-ball center, solid/stripe corners), 9-ball diamond rack (1 apex, 9 center), 15-red Snooker rack + baulk/D/spots, cue-ball spot search.
  2. **Physics, Spin, Pockets & Interpolation** (`>= 5` tests): straight center-line pot, follow (topspin) forward roll, draw (backspin) pullback, side English rail rebound deflection, elevated massé swerve, `computeAimPreview` ghost-ball/tangent orthogonality, `PhysicsSolver::interpolate` pos lerp & unit `Quat` slerp, `ShotTelemetry::reset()` capacity preservation, impact event impulses.
  3. **WPA Heyball Rules** (`>= 5` tests, M2): default `MatchConfig` Heyball startup, legal break (4-rail or pot) keeping open table, fluke pot legal & keeps turn, group lock after legal post-break pot, standard foul awarding ball-in-hand.
  4. **9-Ball Rules** (`>= 5` tests, M2): 9-ball diamond rack startup, lowest-ball-first contact rule, legal pot continues turn, early legal 9-ball pot wins rack, Push-Out phase availability after legal break.
  5. **Snooker Rules** (`>= 5` tests, M2): JOY Q8 9-ft default vs 12-ft WPBSA toggle, red → color alternation, color auto-respot while reds remain, end-game color clearance order, foul point awards (4–7 pts) & break counter.
  6. **AI Opponent** (`>= 5` tests, M2): deterministic seeded AI shot execution in Heyball, 9-Ball, and Snooker; Easy/Medium/Pro difficulty runs produce valid finite shots and advance match state.
  7. **Replay Recorder** (`>= 5` tests, M2): shot recording captures frames/events during simulation, replay playback start/step/stop lifecycle, deterministic replay pose consistency, non-empty recording after multi-ball break, replay reset on new shot/frame.
  8. **Shot Clock** (`>= 5` tests, M2): shot clock disabled by default, enabled 45s countdown decrements with `update(dt)`, shot execution resets clock, `requestShotClockExtension()` adds 30s once per rack, second extension in same rack is rejected/ignored.

### Tier 2 — Boundary & Corner Cases (`e2e_tier2_boundaries`, BVA)
- **Threshold:** `>= 5` boundary tests per major domain:
  - **Physics Speed & Spin Extremes:** `12 m/s` extreme power break (zero tunneling, zero overlap, zero NaN/Inf, finite settle), `0.01 m/s` micro-tap (sleep guard settles cleanly), `0.75R` max radial tip offset `0.75R` max radial spin & `> 1.0R` over-limit tip clamping `> 1.0R` over-limit clamping (both slip), `60°` max cue elevation & negative/over-range elevation clamping, zero-speed / NaN / Inf degenerate `ShotInput` sanitization.
  - **Rounded Pocket Jaw & Table Bounds:** `85 mm` corner & `82 mm` side tight jaw-clip rattle/rejection vs clean center pot, rail corner boundary contacts, head-string (`+0.635 m`) & Snooker D edge clamping (`clampBehindHeadString`, `clampToD`, `isInsideD`, `isBehindHeadString`), `interpolate` at exact `alpha = 0.0`, `0.5`, `1.0`, and out-of-range clamping.
  - **Rules & Clock Boundaries (M2):** shot clock exact `0.00s` expiry foul trigger, 9-Ball 2-foul warning vs 3-consecutive-fouls instant loss boundary, Heyball break 3-rails (foul) vs 4-rails (legal) boundary, Heyball early 8-ball pot loss & scratch-on-8 loss, 9-Ball scratch-on-9 / foul respot edge case, Snooker touching-ball / minimum 4-pt vs 7-pt black foul boundary.

### Tier 3 — Cross-Feature Pairwise Combinations (`e2e_tier3_combinations`)
- Spin + cushion rebound + rounded pocket jaw interaction.
- Fixed-step `1/240s` determinism across simulated `60 Hz`, `120 Hz`, and `144 Hz` frame cadences + smooth `interpolate(prev, curr, alpha)` rendering.
- WPA Heyball break (4-rail legal) + open table + group assignment + shot clock extension interaction (M2).
- 9-Ball break + Push-Out decision (`applyPushOutChoice(true/false)`) + 3-consecutive-fouls tracking (M2).
- Snooker JOY Q8 9-ft vs 12-ft WPBSA + foul choice (`applyFoulChoice`) + color respot & free ball (M2).
- Free Practice undo (`undoPracticeShot`) + retry (`retryPracticeShot`) + free ball placement (`moveBallInPractice`) + shot replay (M2).
- AI vs AI cross-product matrix across all 3 difficulties (`Easy / Medium / Pro`) × all 3 rulesets (`Heyball / 9-Ball / Snooker`) (M2).

### Tier 4 — Real-World Tournament Workloads (`e2e_tier4_workloads`)
- **Threshold:** `>= 10` complete multi-shot realistic match/rack scenarios (M2):
  1. WPA Heyball tournament rack with 45s shot clock + 30s extension + break + group lock + foul BIH + 8-ball finish.
  2. WPA Heyball break foul (kitchen BIH behind head string) recovery & multi-inning duel.
  3. 9-Ball race match with legal break + Push-Out acceptance/pass + lowest-ball sequence + 9-ball win.
  4. 9-Ball 3-consecutive-fouls forfeiture workload after contested safety battle.
  5. Snooker JOY Q8 9-ft frame: break-off, red-color break building, color respot, and foul penalty recovery.
  6. Snooker 12-ft WPBSA full-size table clearance & respotted black tie-breaker workload.
  7. Full Best-of-3 vs. AI Tournament Match (Pro AI, Heyball) driving to frame transitions.
  8. Full vs. AI 9-Ball Match (Medium AI) across multiple innings with zero soft-locks.
  9. Full vs. AI Snooker Frame (Easy AI) with multi-visit scoring and clean phase progression.
  10. Free Practice training workflow: custom ball drag setup, shot execution, replay inspection, undo, retry, and drill reset.
  11. Mixed-mode match switching session (`Heyball -> 9-Ball -> Snooker -> Heyball`) validating clean state reset with zero stale balls/scores/clock leakage.

---

## 4. Automated Headless AI-vs-AI Soak Tester (`pool_soak_test`)

Standalone native executable (`tests/e2e/soak_tester.cpp`, CLI args: `--racks <N>` default `5`, `--seed <S>` default `42`, `--max-turns <T>` default `300`):
- Simulates `>= 5` complete racks **each** across **WPA Heyball**, **9-Ball**, **Snooker**, **Chinese 9-Ball** and **American 8-Ball** (total `>= 25` full racks), cycling `Easy`, `Medium`, and `Pro` AI profiles and deterministically injecting edge-case shots (power breaks, soft safeties, deliberate fouls/scratches, max spin, push-out/foul/break decisions).
- Asserts on **every single physics step and turn**:
  - Zero unhandled exceptions.
  - Zero `NaN` or `Inf` in any ball's `pos`, `vel`, `angVel`, or `orientation`.
  - Zero out-of-bounds active balls (`|x| <= halfWidth + 0.015`, `|z| <= halfLength + 0.015`).
  - Zero permanent ball-ball overlaps among active balls (`distXZ >= 2 * ballRadius - 0.002`).
  - Zero stuck balls / shot timeouts (`!tel.timedOut` and `isAtRest(table)` after every shot).
  - Zero infinite turn loops (every rack finishes cleanly within bounded turn budget).
- Exits `0` with structured soak summary metrics on pass; exits non-zero with exact mode/rack/turn/seed failure diagnostics on any invariant breach.

---

## 5. Headless OpenGL E2E, Frame-Pacing Telemetry & Preview Runner (`scripts/run_e2e.py`)

Zero external `pip` dependencies (pure Python 3 standard library `struct` + `zlib` PNG decoder/validator, with optional Pillow fallback only for exotic interlaced PNGs).

### Dual-Viewport `--e2e-suite` Verification
- Auto-locates `build-linux/3d-pool` (fallback `build-linux/snooker`, overridable via `--bin`).
- Runs under `xvfb-run -a -s "-screen 0 <W>x<H>x24"` with `LIBGL_ALWAYS_SOFTWARE=1` at **both** `1440×900` (desktop) and `1280×720` (laptop):
  ```
  <bin> --nomenu --no-audio --e2e-suite --width <W> --height <H> --telemetry-out <json>
  ```
- Asserts:
  - Process exit code `0` within timeout.
  - Zero OpenGL / GLSL shader / crash error patterns in stdout/stderr.
  - Telemetry JSON contains all 11 contracted keys: `frame_count`, `p50_ms`, `p95_ms`, `p99_ms`, `max_ms`, `fixed_steps_total`, `viewport_checks`, `mode_checks`, `camera_checks`, `shot_checks`, `fullscreen_checks`.
  - Numeric invariants: `frame_count >= 30`, `fixed_steps_total >= 60`, finite monotonic `0 < p50_ms <= p95_ms <= p99_ms <= max_ms`, no catastrophic frame stalls (`p95_ms` at most 3.2 times what `speed-yardstick` takes for its fixed scene on the same machine, before and after the suite; `max_ms <= max_frame_ms`).
  - All 5 functional check groups (`viewport_checks`, `mode_checks`, `camera_checks`, `shot_checks`, `fullscreen_checks`) strictly evaluate to PASS.

### Visual Preview PNG Gallery (`--capture-previews <out_dir>`)
Captures 36 `1280×720` PNG previews (launching with `cwd=<out_dir>` to guard against Raylib `TakeScreenshot()` filename stripping) covering:
1. `01_hero_chinese8.png` (`--mode 8ball --quality high --view hero`)
2. `02_gold_legs.png` (`--mode 8ball --quality high --view legs`)
3. `03_rounded_pocket.png` (`--mode 8ball --quality high --view pocket`)
4. `04_cue_pov.png` (`--mode 8ball --quality high --view cue`)
5. `05_side_rail_elevated_pov.png` (`--mode 8ball --quality high --view side_elevated`)
6. `06_free_orbit_view.png` (`--mode 8ball --quality high --view orbit`)
7. `07_overhead_tactical.png` (`--mode 8ball --quality high --view overhead`)
8. `08_nineball_rack.png` (`--mode 9ball --quality high --view hero`)
9. `09_snooker.png` (`--mode snooker --quality high --view hero`)
10. `10_snooker_overhead.png` (`--mode snooker --quality high --view overhead`)
11. `11_ultra_hdr_bloom.png` (`--mode 8ball --quality ultra --view cue`)
12. `12_career_ladder.png` (`--overlay career`, a new player's ladder)
13. `13_chinese_nineball.png` (`--mode 9ball-cn --view overhead --overlay rack_end`)
14. `14_training_list.png` (`--overlay training`)
15. `15_training_lesson.png` (`--exercise lesson3 --quality high --view cue`)
16. `16_opponent_turn.png` (`--overlay opponent --quality high`)
17. `17_winning_shot.png` (`--mode 8ball --play ai --ai easy --quality high --overlay winning_shot`)
18. `18_match_result.png` (`--mode 8ball --play ai --ai medium --quality high --overlay match_result`)
19. `19_online_room.png` (`--overlay room`; its code differs each time)
20. `20_friend_turn.png` (`--mode 8ball --quality high --overlay friend_turn`)
21. `21_move_balls.png` (`--mode 8ball --play practice --quality high --overlay move_balls`)
22. `22_unfinished_match.png` (`--mode 8ball --play ai --ai medium --quality high --overlay unfinished`)
23. `23_lag.png` (`--mode 8ball --play ai --ai medium --quality high --overlay lag`)
24. `24_saved_positions.png` (`--mode 8ball --play practice --quality high --overlay positions`)
25. `25_cues.png` (`--overlay cues --quality high`)
26. `26_player_card.png` (`--overlay card --quality high`)
27. `27_entrance.png` (`--quality high --overlay entrance`)
28. `28_store.png` (`--overlay store --quality high`)
29. `29_stories.png` (`--overlay story --quality high`)
30. `30_scene.png` (`--overlay story_scene --quality high`)

The online pictures and the `online` stage of the E2E suite play against a friend in the same process, over real connections on the loopback.

Validates every PNG with the pure-stdlib decoder: valid PNG signature/CRC/IHDR/IDAT/IEND, exact `1280×720` dimensions, non-blank luminance (`3.0 < mean_luma < 252.0`), non-zero pixel variance (`stddev_luma > 5.0`), and color richness (`>= 12` distinct quantized RGB buckets). Also provides `--self-test` to validate the PNG decoder and telemetry validator deterministically without requiring a compiled app binary.

---

## 6. Unified Verification Runner (`scripts/run_all_tests.sh`)

Single-command fail-fast Bash entrypoint (`set -euo pipefail`):
1. **Linux Configure & Build:** `cmake -S . -B <build-dir> -DCMAKE_BUILD_TYPE=Release -DPOOL_BUILD_E2E_TESTS=ON` + parallel build (unless `--skip-build`).
2. **Unit & E2E C++ Suites:** `ctest --test-dir <build-dir> --output-on-failure`.
3. **Headless AI Soak Verification:** Verifies `pool_soak_test` runs cleanly (if built).
4. **Headless Mesa GL E2E:** `python3 scripts/run_e2e.py --bin <detected-bin>` at `1440×900` and `1280×720` (unless `--skip-gl-e2e`).
5. **Optional `--previews <dir>`:** Captures and validates the full 30-shot preview gallery via `scripts/run_e2e.py --skip-e2e-suite --capture-previews <dir>`.
6. **Optional `--windows`:** Cross-compiles standalone Windows x64 `3d-pool.exe` via `cmake/mingw-w64-x86_64.cmake`, verifies non-empty PE binary, and audits `x86_64-w64-mingw32-objdump -p` DLL imports against the standard Windows OS DLL allowlist while hard-failing on any MinGW/third-party runtime DLL (`libgcc*`, `libstdc++*`, `libwinpthread*`, `libraylib*`).
