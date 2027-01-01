# 3d-pool — Claude Code guide

Tournament-grade 3D billiards, public name "Black Eight" (working title). Chinese 8-Ball default, American 8-Ball, 9-Ball (American, Chinese), Snooker. C++20, Raylib 5.5 (GL 3.3 core), Dear ImGui, Catch2 v3.7.1, CMake.
**Read `PROJECT.md` first** (milestones, interface contracts, checkpoint status) and `TEST_INFRA.md` (4-tier E2E plan). Do not duplicate them here.

## Build / test (Linux)
- Core + unit tests only (fast): `cmake -S . -B build-tests -G Ninja -DSNOOKER_BUILD_APP=OFF -DSNOOKER_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build-tests --parallel && ctest --test-dir build-tests --output-on-failure`
- With E2E tiers: add `-DPOOL_BUILD_E2E_TESTS=ON` (gated on M1/M2 headers existing, see `tests/e2e/e2e_tests.cmake`).
- Full pipeline: `scripts/run_all_tests.sh` (build, ctest, soak, headless GL E2E). Windows: MinGW toolchain in `cmake/`, MSVC in CI.
- Delegate builds/tests to the `test-runner` subagent so logs stay out of the main context.

## Current state
- M1 to M5 done; what is there and what is open: `PROJECT.md` checkpoint status.
- CMake targets: `pool_core` (pure core), `pool_app_logic` (Raylib-free app logic: camera, stroke, settings, audio synth, window policy, UI helpers), `3d-pool` (the app), `pool_tests` (Catch2). The C++ namespace stays `snooker`; the `SNOOKER_BUILD_APP` / `SNOOKER_BUILD_TESTS` option names are kept.
- Controller: `src/app/input/gamepad.*` (sticks, triggers, menus), `pad_play.*` (layout), `pad_reader.*` (GLFW, app only), `vibration.*` (what is felt), `pad_motor.*` (sends it, Windows), `src/app/ui/pad_symbols.*` (button characters). A change of controls also goes in the Controls sheet and both `docs/MANUAL*.md`.
- Online: `src/net/` (`friend_match.*` = the match between two copies, `relay_rooms.*` / `room_line.*` = rooms), `src/app/online_play.cpp`, server in `docs/RELAY.md`. Every action of the player goes through `GameApp::act`, and whose turn it is through `myTurn()` / `theirTurn()`, never straight to `mc_`.
- Tables: Chinese, snooker and American, a Blender model per pocket size, `tools/table-model/README.md`; build a table's models again after a change of its sizes in `src/core`.
- Arena: a Blender model with its light saved, `tools/room-model/README.md`; the camera's limits there (`rooms::cameraRoom`) and in its `export.py` must agree.
- Testers' version: `src/app/update/` (the ball on the home screen), CMake `POOL_RELEASE`, `scripts/next_release.py`, last job of the workflow. Every push that changes the game becomes a version for testers once all checks pass.
- Playtest site (download, feedback wall, owner's page): `site/`, its own `README.md`; `cd site && npm ci && npm test`. Going online needs the owner's yes.
- App E2E: `build-linux/3d-pool --nomenu --no-audio --e2e-suite --telemetry-out t.json` (under `xvfb-run`), or `python3 scripts/run_e2e.py --capture-previews DIR` for both viewports + the 36-PNG gallery.

## Rules of the codebase
- `src/core/` is pure C++20: no Raylib/ImGui includes, headless-testable, deterministic (fixed 1/240 s step, double precision, SI meters, y=0 is slate top). Seeded RNG only.
- Physics: swept TOI CCD; never add per-frame allocations in the solver (`ShotTelemetry::reset()` is zero-realloc).
- Rules go behind `IRuleset` (`ruleset.hpp`); `match_controller` must not special-case a mode.
- Player-visible text never names a real maker, federation or competitor. The name is in `src/app/branding.hpp`; ctest `branding_check` enforces it. `JoyQ8` / `Heyball` are internal identifiers only.
- `src/core/` never writes sentences: rules report data (`messages.hpp`) and `src/app/text/` words it. Every label goes through `tr`/`trf` with English and Chinese in `strings.hpp`; ctest `chinese_text_check` enforces it (README, "Languages", says what to re-run).
- Every behavior change needs a Catch2 test in the same change. Never skip or weaken a test to get green.
- Keep MSVC `/W4` and GCC `-Wall -Wextra -Wpedantic` clean. MSVC uses a static CRT across all targets.

## Workflow
- Branch `claude/wonderful-archimedes-2nlu2m` is based on `feat/joy-q8-upgrade`. Do not push to other branches without permission.
- Small diffs, one milestone at a time. Use `physics-reviewer` before finishing anything that touches the solver, geometry, or rules.
