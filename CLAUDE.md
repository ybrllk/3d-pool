# 3d-pool — Claude Code guide

Tournament-grade JOY Q8 3D billiards (Heyball default, 9-Ball, Snooker). C++20, Raylib 5.5 (GL 3.3 core), Dear ImGui, Catch2 v3.7.1, CMake.
**Read `PROJECT.md` first** (milestones, interface contracts, checkpoint status) and `TEST_INFRA.md` (4-tier E2E plan). Do not duplicate them here.

## Build / test (Linux)
- Core + unit tests only (fast): `cmake -S . -B build-tests -G Ninja -DSNOOKER_BUILD_APP=OFF -DSNOOKER_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build-tests --parallel && ctest --test-dir build-tests --output-on-failure`
- With E2E tiers: add `-DPOOL_BUILD_E2E_TESTS=ON` (gated on M1/M2 headers existing, see `tests/e2e/e2e_tests.cmake`).
- Full pipeline: `scripts/run_all_tests.sh` (build, ctest, soak, headless GL E2E). Windows: MinGW toolchain in `cmake/`, MSVC in CI.
- Delegate builds/tests to the `test-runner` subagent so logs stay out of the main context.

## Current state
- M1 done: 25/25 Catch2 (18 physics in `tests/test_physics.cpp`, 7 rules in `tests/test_rules.cpp`). M2 to M6 not started; see `PROJECT.md`.
- CMake targets are still named `snooker_core` / `snooker` / `snooker_tests` and namespace is `snooker`. Rename to `pool_core` / `3d-pool` / `pool_tests` happens in M5; do not rename early.

## Rules of the codebase
- `src/core/` is pure C++20: no Raylib/ImGui includes, headless-testable, deterministic (fixed 1/240 s step, double precision, SI meters, y=0 is slate top). Seeded RNG only.
- Physics: swept TOI CCD; never add per-frame allocations in the solver (`ShotTelemetry::reset()` is zero-realloc).
- Rules go behind `IRuleset` (`ruleset.hpp`); `match_controller` must not special-case a mode.
- Every behavior change needs a Catch2 test in the same change. Never skip or weaken a test to get green.
- Keep MSVC `/W4` and GCC `-Wall -Wextra -Wpedantic` clean. MSVC uses a static CRT across all targets.

## Workflow
- Branch `claude/wonderful-archimedes-2nlu2m` is based on `feat/joy-q8-upgrade`. Do not push to other branches without permission.
- Small diffs, one milestone at a time. Use `physics-reviewer` before finishing anything that touches the solver, geometry, or rules.
