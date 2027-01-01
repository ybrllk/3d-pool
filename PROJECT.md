# Project: 3d-pool (public name: Black Eight, a working title)

> **Branding (2026-12-22, user-approved):** nothing the player sees may name a real table maker,
> federation or competitor. The public name lives in `src/app/branding.hpp`; the default mode is shown
> as "Chinese 8-Ball". `scripts/check_branding.py` (ctest `branding_check`) enforces it. "JOY Q8",
> "Heyball" and "WPBSA" below, and in C++ identifiers, are internal names for the table presets and
> rule sets only.

## Architecture
Native **C++20 + Raylib 5.5 (OpenGL 3.3 Core) + Dear ImGui v1.91.6 + `raudio` (`miniaudio`) + Catch2 v3.7.1 + CMake** desktop application producing a lightweight standalone Windows executable **`3d-pool.exe`** (~6–8 MB) and Linux executable **`3d-pool`**.

- **Core Library (`pool_core`, static library — zero Raylib/UI dependency, 100% headless-testable):**
  - `types.hpp`: Double-precision SI meters (`1.0 unit = 1.0 m`, `y = 0` slate top), `Vec2/Vec3/Quat`, `BallState`, `TableSpec` presets, `ShotInput`, `ImpactEvent`, `ShotTelemetry`, `TableState`.
  - `table_geometry.*`: Single-source-of-truth parametric rails, C1-tangent circular pocket knuckles, angled jaw throat walls, curved back-liner arcs, drop holes at WPA shelf depths (corners behind the knuckle tangents, 25-57 mm; side pockets 6 mm behind the nose line, so a ball whose centre is over the hole drops even while touching a jaw), spots/D/head-string/kitchen validation, racks for WPA Heyball (15-ball), 9-Ball (diamond), and Snooker (15-red).
  - `physics_solver.*`: Strict `1/240s` fixed timestep with event-driven swept TOI CCD (sphere-sphere, sphere-rail, sphere-knuckle), interleaved ball/wall projection, groups of touching balls hit all at once (`cluster_impact.cpp`), rail-local spin & nose-height torque, full English (follow/draw/side/throw/squirt/swerve), aligned sleep guards, `NaN/Inf` sanitizer, `computeAimPreview`, `interpolateTableState`.
  - `ruleset.hpp` + `heyball_rules.*` + `american_eightball_rules.*` + `nineball_rules.*` + `chinese_nineball_rules.*` + `snooker_rules.*`: Modular `IRuleset` architecture covering WPA Heyball (default, optional 45s shot clock + 30s extension), American 8-ball (`heyball_rules` with its own break), 9-Ball (Push-Out, 3-foul), and Snooker (12-ft WPBSA table).
  - `ai_player.*`: Seeded deterministic AI (`Easy / Medium / Pro` with lookahead simulation & safety/BIH planner).
  - `replay_recorder.*`: Pure-core 60 Hz keyframe + `ImpactEvent` shot replay recorder & playback controller.
  - `match_controller.*`: Owns fixed-timestep accumulator (`prevTable_`, `currTable_`, `renderTable_`), active `IRuleset`, `AIPlayer`, `ReplayRecorder`, `ShotClock`, `35s` shot safety timeout, Practice undo/retry/free-drag.
- **Application Layer (`3d-pool` / `3d-pool.exe`):**
  - `renderer/`: Material-batched procedural JOY Q8 3D table (`MeshBuilder`, ~12 static draw calls), unified linear-space GLSL 330 `PbrShader` (Cook-Torrance GGX + clearcoat + rectangular canopy area-light + analytical arena IBL + velvet cloth sheen + SDF mode-aware cloth markings + ACES Filmic), procedural anti-aliased ball/cloth/wood/net/nameplate textures, dimmed tournament arena + overhead rectangular LED canopy, optional `Ultra` RGBA16F HDR bloom FBO (`PostProcess`).
  - `input/`: Framerate-independent polar-damped 4-mode `CameraRig` (`CueAim`, `FreeOrbit`, `TopDown`, `DynamicShotFollow`) + zero-conflict `StrokeController` (default Pull-Back & Release + Velocity Push-Through toggle, live scroll-wheel & arrow-key micro-adjust during pull-back, Space touchpad toggle, `Shift` `0.15×` precision aim).
  - `window_manager.*`: Borderless Windowed Fullscreen (`F`/`F11`/`Alt+Enter`/HUD button), focus-loss `TOPMOST` cleanup + stroke cancel + mouse-delta suppression, minimized guard, `IsWindowResized()` FBO sync.
  - `audio/`: Every sound is synthesised (`sfx_synth`: cue, balls, cushions, jaws, pockets, table, UI) and mixed by our own 64-voice stereo `mixer` with rolling, room echo and a limiter (`dsp`); `audio_engine` streams it through `raudio` (`miniaudio`). All but the last is Raylib-free and tested headless.
  - `ui/`: Fixed-lifecycle `ImGuiRaylibBackend`, responsive minimal Broadcast HUD, Spin Dial w/ shrinking miscue circle, animated `ToastSystem`, Mode/AI selector & compact Pause/Settings drawer, INI `settings_io.*`.
- **Automated Testing & Preview Pipeline:**
  - Catch2 unit suites (`pool_tests`) + Dual-Track E2E suite (`tests/e2e/*` Tiers 1–4 + `soak_tester`) + `scripts/run_e2e.py` (`xvfb-run` Mesa GL E2E at `1440×900` & `1280×720`, frame-pacing telemetry & visual preview PNG generator) + `scripts/run_all_tests.sh` + MinGW-w64 `3d-pool.exe` cross-compile & `.github/workflows/windows-build.yml`.

## Code Layout
```
CMakeLists.txt                       # Targets: pool_core, imgui_lib, 3d-pool (3d-pool.exe), pool_tests (+ optional tests/e2e/e2e_tests.cmake)
cmake/mingw-w64-x86_64.cmake         # MinGW-w64 Windows x64 toolchain
.github/workflows/windows-build.yml  # Linux Catch2+Soak + Windows MSVC Release 3d-pool.exe ZIP
src/core/
  types.hpp                          # [M1] Core math, BallState, TableSpec presets, ImpactEvent, ShotTelemetry
  table_geometry.hpp/.cpp            # [M1] JOY Q8 & 12ft parametric geometry, rounded pocket jaws/throats, racks, BIH validation
  physics_solver.hpp/.cpp            # [M1] 1/240s fixed step + TOI CCD + spin + pockets + aim preview + interpolation; cushions/jaws use a stepped nose-contact impact (Mathavan et al. 2010)
  cluster_impact.cpp                 # Hits on 3+ (nearly) touching balls: Hertz contact, all pairs at once
  ruleset.hpp                        # [M2] IRuleset, GameRulesetType, PlayMode, AIDifficulty, RulesState, ShotClockState
  heyball_rules.hpp/.cpp             # [M2] WPA Heyball (Chinese 8-Ball) ruleset
  american_eightball_rules.hpp/.cpp  # American 8-ball: the same with a break of its own
  nineball_rules.hpp/.cpp            # [M2] 9-Ball ruleset (lowest-ball, Push-Out, 3-foul)
  chinese_nineball_rules.hpp/.cpp    # Chinese tournament 9-ball for points (10 / 7 / 4), break choices
  snooker_rules.hpp/.cpp             # [M2] WPBSA Snooker (12-ft)
  ai_player.hpp/.cpp                 # [M2] Seeded Easy/Medium/Pro AI shot & safety planner; side spin, jumps, push-outs; kicks off the cushions when snookered
  jump_watch.hpp/.cpp                # Which ball the cue ball jumped over, by the snooker definition
  ai_stroke.hpp/.cpp                 # Timing of the computer's visible stroke: study, practice strokes, backswing, hit
  replay_recorder.hpp/.cpp           # [M2] 60 Hz shot replay recorder & playback controller
  match_controller.hpp/.cpp          # [M2] Fixed-step accumulator, interpolation, active ruleset/AI/clock/replay coordinator
src/net/                             # Online play; Raylib-free, target pool_net
  codec.hpp/.cpp                     # Shots, choices, settings and results as checked bytes
  friend_match.hpp/.cpp              # A match between two copies: the actions of both in order, compared after every shot; reconnecting
  relay_rooms.*, relay_server.*      # Rooms by code with limits; the server around them (tools/pool_relay.cpp, docs/RELAY.md)
  room_line.*, sockets.*             # HostLine and GuestLine: a code on this network (found by UDP broadcast) or through a server; TCP
src/app/
  app_settings.hpp                   # [M3/M4/M5] Settings struct (Low/Med/High/Ultra, StrokeStyle, DisplayMode, Audio, Camera)
  window_manager.hpp/.cpp            # [M4] Borderless Fullscreen, resize/FBO sync, minimize/focus-loss guards
  settings_io.hpp/.cpp               # [M4] Zero-dependency INI persistence
  user_files.hpp/.cpp                # Per-user folder, safe writes with a backup (settings and the career)
  career/rivals.hpp/.cpp             # The 20 rivals: strength, style, game, length, pockets; matchFor() makes the match
  career/progress.hpp/.cpp           # MatchTracker (stars, runs, pots), unlocking, career.ini
  career/looks.hpp/.cpp              # The nine cloths and how each is had (looks only)
  cues/cue_styles.* / cue_rack.*     # The 24 cue styles, who owns them, the player's four, which cue is in hand, the rivals' cues
  cues/cue_shape.* / cue_art.*       # Size of the four types; the painter of the handles and the small views
  cues/cue_trial.*                   # The table a cue is tried on
  ui/cues_model.* / cues_screen.cpp  # The Cues screen; the cue itself is drawn by SceneRenderer::renderShowroom
  card/card_items.* / entrance.*     # The five parts of the player's card and what they are; how it moves in and beside a result
  card/card_book.* / titles.*        # card.ini with titles won and the last 200 shots; when a title is won (how_you_play.* makes the chart)
  card/card_art.* / ui/card_view.*   # The painter of frames, backgrounds and balls; the card drawn on the screen
  ui/card_model.* / card_screen.cpp  # The My card screen, the entrance, the card beside the result; card_play.cpp ties it to the game
  card/card_motion.* / card_scenes.* / rank_art.* # What moves over a card; the painted backgrounds; the rank's emblem, banner and frame
  cues/cue_gallery.*                 # The painter of the eight painted cues
  rank/rank.* / ui/rank_view.*       # Points, tiers and the rival that fits them (rank.ini); the emblem and the screen after a match; rank_play.cpp ties them to the game
  opening/* / opening_play.cpp       # The break at the start and the ball or circle between screens
  rooms/room_looks.* / room_art.* / letters.* # The rooms' light, the painter of their walls, floors and signs, and its letters
  rooms/room_choice.* / room_pictures.* # Which room each kind of match has; the pictures painted ahead on other threads
  update/*, update_play.cpp          # The testers' game asks the site for a newer version, loads it, takes its place (windows_update.* = WinHTTP and files)
  dev_account.*                      # The test account (--dev) of builds for testers
  e2e_suite.cpp                      # The game checking itself (--e2e-suite)
  items/ownership.*                  # One item of any kind, how it is had (free, won, Chalk, Golden Eights), and who has it
  store/goods.* / purse.* / pay.*    # Everything there is with its price, and the sets; chalk.ini and buying; what a rack and the once-only rewards pay
  ui/store_model.* / store_screen.cpp # The Store screen and its small window; store_play.cpp ties both to the game
  ui/career_model.* / career_screen.cpp # The ladder screen
  story/story.hpp / cast.* / stories.*  # The shape of a story and who is in them; the six, one file each, as data
  story/play.* / progress.* / telling.* # From a chapter to a match and back; stories.ini; which page comes next, and keys that skip but never slip
  story/people.*                     # The painter of the flat people
  ui/story_model.* / story_screen.cpp / scene_screen.cpp # The heroes, the path, scenes, choices, the card before a match, the end; story_play.cpp ties them to the game
  training/flow.hpp/.cpp             # One go at a lesson or drill (core/training.*): judge, pause, next balls
  training/progress.hpp/.cpp         # Lessons done, best scores, training.ini
  ui/training_model.* / training_screen.cpp # The Training screen, the card over the table, the result
  moments/match_stats.hpp/.cpp       # Both players' figures in a match, and the moments worth calling out
  moments/winning_shot.hpp/.cpp      # Which part of the replay to show after a winning pot, and from where
  moments/records.hpp/.cpp           # Best run, highest break, matches won against the computer: records.ini
  ui/moments_model.hpp/.cpp          # Their words and rows, match point included
  match_seed.hpp                     # New seed per match (`--seed N` repeats one; automated runs use 42)
  gl_probe.hpp/.cpp                  # OpenGL 3.3 check before InitWindow + fatal-error dialog
  audio/room_synth.hpp/.cpp          # Voices, clapping, the room's air and the game's own music, all synthesised
  rooms/room_sound.hpp/.cpp          # When the crowd hushes, talks and claps, and where music plays; room_play.cpp ties it to the match
  story/acting.hpp/.cpp              # How the people in a story move while they speak, and how the words come
  audio/sfx_synth, dsp, mixer        # [M4] Synthesised sounds, echo and limiter, mixing (no Raylib)
  audio/audio_engine.hpp/.cpp        # [M4] Streams the mixer through raudio/miniaudio + Mute
  input/camera_rig.hpp/.cpp          # [M4] Polar-damped 4-mode camera + smooth transitions + wall ray-shortening; the TV camera of the cue view
  input/stroke_controller.hpp/.cpp   # [M4] Dual Pull-Release / Push-Through stroke, scroll/arrow live micro-aim, touchpad Space, controller triggers
  input/gamepad.hpp/.cpp             # Controllers: dead zones, triggers, the pad in use, menu keys, which device the hints follow
  input/pad_play.hpp/.cpp            # The controller layout: what each stick and button does in a match
  input/pad_reader.hpp/.cpp          # Reads the pads from GLFW (app target only)
  renderer/pbr_shader.hpp/.cpp       # [M3] Linear GLSL 330 GGX PBR + clearcoat + LED canopy + IBL + SDF cloth + ACES
  renderer/mesh_builder.hpp/.cpp     # [M3] Static material-batched procedural mesh accumulator
  renderer/procedural_textures.hpp/.cpp # [M3] Anti-aliased ball textures (1-15, 6-dot cue, snooker), cloth normal, wood, net, nameplate
  renderer/table_model.hpp/.cpp      # Reads the tables' models (assets/table, made by tools/table-model); no Raylib
  inflate.hpp/.cpp                   # Unpacks it
  renderer/post_process.hpp/.cpp     # [M3] Ultra-tier RGBA16F HDR bloom/vignette FBO w/ resize rebuild
  renderer/ball_detail.hpp           # How finely a ball is built for its size on the screen (pure)
  renderer/cue_line.hpp              # Where the cue lies, for its picture and its shadow (pure)
  renderer/grade.hpp                 # The last touch of colour, shared by both ways to the screen (GLSL)
  renderer/cut_sheet.hpp/.cpp        # The cloth over the slate, with the pocket holes in its shape (pure)
  renderer/rounded_outline.hpp/.cpp  # Outline of the tables with round corners, and how round each kind is (pure)
  renderer/cabinet_parts.hpp/.cpp    # Soft skins and mouldings that cabinets are made of
  renderer/tournament_cabinets.hpp/.cpp # Cabinets of the full-size snooker table and the American one
  renderer/shared_corners.hpp/.cpp   # Corners that triangles have in common, for the graphics card (pure)
  renderer/room_model.hpp/.cpp       # Reads the arena's model (assets/room, made by tools/room-model); no Raylib
  renderer/table_mesh.hpp/.cpp       # [M3] Rails, cushions and pockets, with the cabinet of each table
  renderer/ball_renderer.hpp/.cpp    # [M3] Dynamic-radius PBR clearcoat balls + contact shadows + interpolated poses
  renderer/cue_renderer.hpp/.cpp     # [M3] Tapered cue mesh (dynamic ballRadius) + Full/Short/Pro aim assist
  renderer/club_scene.hpp/.cpp       # [M3] Dimmed modern billiards arena + suspended rectangular LED canopy
  ui/imgui_raylib.hpp/.cpp           # [M5] ImGui v1.91.6 backend (fixed lifecycle order, focus, DPI, dual fonts, broadcast theme)
  rooms/score_board.hpp/.cpp         # What stands where on the arena's screens; ui/board_paint.* paints it
  ui/theme.hpp/.cpp                  # Colours, shared shapes and ImGui style ("Ball colours", chosen by the user 2026-12-22)
  moments/positions.hpp/.cpp         # Table positions the player kept to practise, one file each
  ui/positions_model.hpp/.cpp        # The words of that sheet
  input/fast_forward.hpp/.cpp        # Holding Space or A while the balls roll: three times the speed, the same shot
  input/vibration.hpp/.cpp           # What the player's own shot feels like on a controller, and the message to the pad
  input/pad_motor.hpp/.cpp           # Sends it, on Windows, from a thread of its own (app only)
  ui/pad_symbols.hpp/.cpp            # Controller buttons as characters, for three kinds of pad
  text/strings.hpp/.cpp              # Every label in English and Chinese; a missing one does not compile
  text/language.hpp/.cpp             # The language in use, the player's choice and the system's
  text/match_text.hpp/.cpp           # Words for what the rules report (`core/messages.hpp`: Notice, FoulCause, BallOn)
  text/names.hpp/.cpp                # Names of modes, pocket sizes, graphics levels and players
  ui/home_model.hpp/.cpp             # Home screen options and layout (Raylib/ImGui-free, tested)
  ui/hud.hpp/.cpp                    # [M5] Minimal responsive Broadcast HUD (3 modes, ball trays, shot clock, replay, fullscreen/mute)
  ui/menus.hpp/.cpp                  # [M5] Mode/AI/Table selector, Push-Out/Foul modals, compact Pause/Settings drawer, Controls cheatsheet
  ui/spin_widget.hpp/.cpp            # [M5] Interactive Spin Dial w/ shrinking miscue circle, power bar & Cancel Shot button
  ui/toast_system.hpp/.cpp           # [M5] Animated foul-reason & alert toast banners
  ui/online_model.hpp/.cpp           # Play a friend, the room and lost connections: layouts, typing, words
  online_play.cpp                    # The half of GameApp that has a friend at the other end; online_server.hpp: the room server's address
  friend_bot.hpp                     # A friend in the same process, for previews and the E2E suite
  main.cpp                           # [M5] Main loop integration + CLI flags (--e2e-suite, --screenshot, --mode, --quality, --view, --width, --height, --telemetry-out, --no-audio)
tests/
  test_physics.cpp                   # [M1] Physics invariant & glitch regression Catch2 tests
  test_rules.cpp                     # [M2] Snooker rules Catch2 tests
  test_heyball_rules.cpp             # [M2] WPA Heyball rules Catch2 tests
  test_nineball_rules.cpp            # [M2] 9-Ball rules Catch2 tests
  test_american_eightball_rules.cpp  # American 8-ball: the break, its choices, the computer
  test_chinese_nineball_rules.cpp    # Chinese 9-ball rules and points matches
  test_break_physics.cpp             # Racks and clusters: symmetric, conserving, spread like elastic contact
  test_online.cpp, test_rooms.cpp    # A match between two copies over a bad line; rooms, codes and the relay
  test_online_ui.cpp                 # The online screens without a window
  test_vibration.cpp                 # Vibration: strengths, fading, which pad, the message, the switch
  test_gamepad.cpp                   # Controllers: sticks, triggers, strokes, layout, menus, symbols
  test_text.cpp                      # English and Chinese wording: complete, drawable, right in every message
  test_camera_audio.cpp              # [M4] Camera damping, stroke micro-aim, settings IO & PCM synth tests
  e2e/                               # [E2E Track] Exclusive E2E test suite (Tiers 1-4 + AI soak + e2e_tests.cmake)
scripts/
  run_e2e.py                         # (speed is judged by tools/speed_yardstick.cpp on the same machine) [E2E Track] xvfb-run Mesa GL E2E, fullscreen/resize, frame-pacing telemetry & preview PNG capture
  run_all_tests.sh                   # [E2E Track] Unified test & build verification runner
```

## Feature Inventory
Every feature from `ORIGINAL_REQUEST.md` and Phase 0 survey is assigned a Milestone (zero unassigned):
| # | Feature | Description | Milestone | Source |
|---|---------|-------------|-----------|--------|
| 1 | Fixed-timestep physics + interpolation | `1/240s` accumulator (`dt<=0.05s`) + `pos` lerp & `Quat` slerp rendering | M1, M2, M3 | ORIGINAL_REQUEST Phase 1 |
| 2 | Swept TOI CCD & zero overlap | Event-driven sphere-sphere/rail/knuckle TOI + interleaved projection passes | M1 | ORIGINAL_REQUEST Phase 1 |
| 3 | Realistic billiard physics & full English | `0.94–0.96` ball-ball, `0.78–0.85` rail, slide-to-roll cloth, follow/draw/rail-local side/throw/squirt/swerve | M1 | ORIGINAL_REQUEST Phase 1 |
| 4 | Rounded JOY Q8 pocket jaws | `85 mm` corner / `88 mm` side rounded jaws, throat walls, back-liner arc, WPA shelf depths (corner drop clear of the jaws; side-pocket hole overlaps the jaw zone, as on a real table), realistic rattle/reject. `PocketSize` (`tableSpecFor`/`withPocketSize`): Pro = this JOY cut; Club `100/108 mm` and Standard (app default, WPA `114.3/127 mm`, 142°/104° facings, 10/8 mm jaw noses, 28/6 mm shelves) scale with the ball. Every table has a `10 mm` rounded slate edge (`pocketEdgeRadius`): a ball over it rolls in at `(5/7) g sinθ cosθ` unless rolling resistance holds it (<1 mm in) | M1 | ORIGINAL_REQUEST Phase 1 & 2 + user request 2026-12-20 |
| 5 | Sleep guards, timeout & zero hot-path allocs | Aligned linear/angular rest thresholds, `35s` shot timeout, `NaN/Inf` guard, pre-reserved vectors/fixed ring buffers, VSync default | M1, M2, M4 | ORIGINAL_REQUEST Phase 1 |
| 6 | Chinese 9-ft table: exact proportions & 6 gold legs | `2540×1260 mm` play, `2820×1540×850 mm` outer, 6 eight-sided gold legs (new cabinet 2026-12-28) | M3 | ORIGINAL_REQUEST Phase 2 |
| 7 | Red rails, silver band, red panel & nameplates | Polished red rails with round corners & 18 sight markers, wide silver band, dark red panel over a gold foot, white leather pockets & nameplates (`brand::kNameplate`) | M3 | ORIGINAL_REQUEST Phase 2 |
| 8 | Leather pocket hoods, woven nets & wire runners | Perforated open slate pockets, cream/white leather hoods, braided/woven nets, curved brass/copper wire ball-catch runners | M3 | ORIGINAL_REQUEST Phase 2 |
| 9 | Tournament green cloth & mode-aware markings | Napped wool normal/roughness/sheen + crisp head string (`635 mm`), foot spot (`635 mm`), Snooker baulk/D/spots | M3 | ORIGINAL_REQUEST Phase 2 |
| 10 | Arena lighting, PBR clearcoat balls & presets | Overhead rectangular LED canopy, grounded contact shadows, 6-dot Pro-Cup cue ball, anti-aliased 1–15 solids/stripes & snooker balls, analytical arena IBL, ACES Filmic, dimmed arena, `Low/Medium/High/Ultra` presets (`High` default, `Ultra` HDR bloom) | M3 | ORIGINAL_REQUEST Phase 2 + Follow-up |
| 11 | Framerate-independent 4-mode damped camera | Exponential polar damping, smooth transitions, ray-shortened wall clamp; `1` Cue Aim, `2` Free 3D Orbit (plain scroll zoom), `3` Top-Down Tactical, `4` Dynamic Shot-Follow | M4 | ORIGINAL_REQUEST Phase 3 |
| 12 | Precision controls, dual stroke & touchpad | Pull-Back & Release (default) + Velocity Push-Through toggle, live scroll-wheel & arrow-key micro-adjust during pull-back, Space touchpad toggle, `Shift` `0.15×` micro-aim, Cancel Shot button, zero RMB conflict | M4, M5 | ORIGINAL_REQUEST Phase 3 + Follow-up |
| 13 | Aim assist & Spin Dial | `Full / Short / Pro Off` Ghost Ball, aim line, object path & cue tangent; interactive Spin Dial w/ a safe circle (`0.60R` soft to `0.50R` full power) outside which the tip slips (`src/core/miscue.*`) | M3, M4, M5 | ORIGINAL_REQUEST Phase 3 |
| 14 | WPA Heyball (Default Mode) | `57.15 mm` 15-ball rack, flukes legal (group balls), called pocket on the 8, 4-rail-or-pot break, open after break, kitchen/full BIH, optional 45s shot clock w/ 10s warn, 5s countdown, `1×30s` ext | M2, M5 | ORIGINAL_REQUEST Phase 4 |
| 15 | 9-Ball Mode | `57.15 mm` diamond rack, lowest-ball-first, early legal 9-ball win, Push-Out after legal break, 3-consecutive-fouls loss | M2, M5 | ORIGINAL_REQUEST Phase 4 |
| 16 | Snooker Mode (12-ft) | `52.5 mm` 15 reds + 6 colors, red-color alternation, auto respot, clearance order, 4–7 pt fouls, break counter, touching/free ball, Solo Practice fix | M2, M5 | ORIGINAL_REQUEST Phase 4 + Follow-up |
| 17 | Play Modes (2P / AI / Free Practice) | Local 2-Player, vs. AI (`Easy / Medium / Pro` lookahead), Free Practice (free ball placement, undo, retry) | M2, M5 | ORIGINAL_REQUEST Phase 4 |
| 18 | Borderless Fullscreen & resize integrity | `F`/`F11`/`Alt+Enter` + HUD button, `Esc` opens Pause Drawer, focus-loss & minimize guards, FBO/aspect/ImGui resize sync | M4, M5 | ORIGINAL_REQUEST Phase 5 + Follow-up |
| 19 | Broadcast HUD, Replay & Settings Drawer | Responsive scoreboard, ball group trays, shot clock, animated Foul Reason Toasts, Instant Shot Replay (`0.5×`/`1.0×`), compact Pause/Settings drawer, Controls cheatsheet, INI persistence | M2, M5 | ORIGINAL_REQUEST Phase 5 |
| 20 | Procedural velocity-scaled SFX | `raudio`/`miniaudio` cue strike, polyphonic stereo phenolic clacks, rail thumps, leather/wire pocket rattle, countdown/UI cues, Mute toggle | M4, M5 | ORIGINAL_REQUEST Phase 5 |
| 21 | Automated test suite, `3d-pool.exe` & previews | Catch2 physics & rulesets, multi-rack AI soak tester, `xvfb-run` GL E2E (1440×900 & 1280×720, frame pacing), MinGW `3d-pool.exe` + DLL check, visual preview PNGs, Tier 5 adversarial hardening | E2E Track, M5, M6 | ORIGINAL_REQUEST Phase 6 + Follow-up |

## Milestones
| # | Name | Scope | Dependencies | Status |
|---|------|-------|-------------|--------|
| M1 | Core Physics & JOY Q8 Parametric Geometry | `types.hpp`, `table_geometry.*`, `physics_solver.*`, `test_physics.cpp`, optional E2E CMake hook | none | **DONE** (review fixes applied; physics suite green) |
| M2 | Multi-Mode Rules Engine, AI, Clock & Replay | `ruleset.hpp`, `heyball_rules.*`, `nineball_rules.*`, `snooker_rules.*`, `ai_player.*`, `replay_recorder.*`, `match_controller.*`, Catch2 rules tests 
| M3 | JOY Q8 3D Table, PBR Shaders, Balls & Arena | `pbr_shader.*`, `mesh_builder.*`, `procedural_textures.*`, `post_process.*`, `table_mesh.*`, `ball_renderer.*`, `cue_renderer.*`, `club_scene.*`, `app_settings.hpp` 
| M4 | Smooth 4-Mode Camera, Stroke, Fullscreen & Audio | `camera_rig.*`, `stroke_controller.*`, `window_manager.*`, `audio_engine.*`, `settings_io.*`, `test_camera_audio.cpp` | M2, M3 | **DONE** |
| M5 | Broadcast HUD, Menus, Full App Integration (`3d-pool.exe`) & CI | `imgui_raylib.*`, `hud.*`, `menus.*`, `spin_widget.*`, `toast_system.*`, `main.cpp`, `CMakeLists.txt`, `windows-build.yml`, `README.md` | M4 | **DONE** (`spin_widget` folded into `Hud::spinDial`, `toast_system` is `ui/toast_queue`; targets renamed `pool_core` / `pool_app_logic` / `3d-pool` / `pool_tests`; built-in `--e2e-suite`) |
| E2E | E2E Testing Track (Parallel) | `TEST_INFRA.md`, `tests/e2e/*` (Tiers 1–4 + `soak_tester`), `scripts/run_e2e.py`, `scripts/run_all_tests.sh`, `TEST_READY.md` | none (runs parallel; builds against Interface Contracts) | **PASSING** (Tiers 1–4 + soak in ctest; `scripts/run_e2e.py` green at 1440×900 and 1280×720 with the 13-PNG gallery) |
| M6 | Final Milestone — E2E Pass (Tiers 1–4) + Tier 5 Hardening + Windows `.exe` & Previews | Phase 1: 100% pass Tiers 1–4 + MinGW `3d-pool.exe` + DLL check + preview screenshots; Phase 2: Tier 5 adversarial coverage hardening | M5, E2E | **IN PROGRESS** |

## Checkpoint Status

M1 to M5 and the Linux and Windows builds are done, with everything the README lists. Each design is in `docs/superpowers/specs/`.
- **Since then:** Chinese 9-ball, both languages, controller, training, computer's cue, match moments, online play, cues, player card, store, six stories.
- **Polish round (2026-12-24):** opening, transitions, ranks, moving cards, eight more cues, a room for each kind of match, which the player can change, a check for bugs and exploits.
- **Raising the look (2026-12-27):** a table for each game (snooker always on the 12-ft one; American pool has its own, black with blue cloth
  and its own pockets; both with round corners), furnished rooms with shadows, stories whose people move and speak, sounds tuned to the owner's own table, and the
  sound of the room (off until turned up).
- **American 8-ball and the new Chinese table (2026-12-28):** 8-Ball has a Rules choice as 9-Ball has. The Chinese games got red rails, a silver band,
  six gold legs and white leather pockets.
- **The Chinese table as a Blender model (2026-12-30):** `tools/table-model` builds it from `TableGeometry` for each pocket size, with the light
  on it worked out beforehand; `assets/table` goes into the program (`cmake/embed.cmake`), `renderer/table_model.*` reads it. Low keeps the
  procedural table. A change of the Chinese table's sizes needs the models built again (`tests/test_table_model.cpp` fails until then).
- **Snooker and American tables as Blender models (2026-12-31):** made, stored and tested the same way, three pocket sizes each; the simple ones stay for Low.
- **The arena as a Blender model (2027-01-01):** a final on television, dark and calm. `tools/room-model` builds and lights it, the game
  shows the saved light (130,000 triangles, no light worked out while playing, the same on Low) with live names and score on the
  screens. Design: `docs/superpowers/specs/2027-01-01-arena-design.md`. The club is the next room, if the owner likes this one.
- **Open, for the owner:** a verdict on the room's sound and music, a server for room codes (ranked plays the computer until there is one), the Steam account with Golden Eights, a play test.

## Interface Contracts

### 1. Coordinate System & `TableSpec` (`src/core/types.hpp`, namespace `snooker`)
- **Namespace:** Keep `namespace snooker` across `src/core/` to minimize churn and maintain clean symbol compatibility with existing code/tests.
- **Units:** `1.0 unit = 1.0 meter`, slate surface at `y = 0.0`, `+z` toward head/baulk cushion, `-z` toward foot/rack cushion, `±x` side rails.
- **`TableSpec` additions (preserving existing field names where sensible):**
  - `double playWidth` (`1.260` JOY Q8; `1.778` 12ft Snooker)
  - `double playLength` (`2.540` JOY Q8; `3.569` 12ft Snooker)
  - `double outerWidth` (`1.540` JOY Q8; `2.118` 12ft Snooker)
  - `double outerLength` (`2.820` JOY Q8; `3.909` 12ft Snooker)
  - `double totalHeight` (`0.850` JOY Q8; `0.900` 12ft Snooker)
  - `double railTopY` (`0.050`), `double floorY` (`-0.800` JOY Q8; `-0.860` 12ft Snooker)
  - `double ballRadius` (`0.028575` pool 57.15 mm; `0.02625` snooker 52.5 mm), `double ballMass` (`0.170` pool; `0.142` snooker)
  - `double cornerMouthWidth` (`0.085` JOY Q8; `0.086` 12ft), `double middleMouthWidth` (`0.082` JOY Q8; `0.089` 12ft)
  - `double headStringZ` (`+0.635` JOY Q8 = 635 mm from head cushion `+1.270`), `double footSpotZ` (`-0.635` JOY Q8 = 635 mm from foot cushion `-1.270`)
  - `double baulkFromHead`, `double dRadius`, `double brownSpotZ`, `double blueSpotZ`, `double pinkSpotZ`, `double blackSpotZ` (valid for both JOY Q8 scaled Snooker and 12ft WPBSA Snooker)
  - `bool isJoyQ8` (`true` for JOY Q8 presets, `false` for 12ft WPBSA)
  - Static factory presets:
    - `static TableSpec joyQ8Heyball();` (default constructed `TableSpec` = `joyQ8Heyball()`!)
    - `static TableSpec joyQ8NineBall();`
    - `static TableSpec joyQ8Snooker();`
    - `static TableSpec wpbsa12ftSnooker();`
- **Ball Identity (`BallState`):**
  - `enum class BallGroup { Cue, Solid, Stripe, Eight, Nine, SnookerRed, SnookerColor };`
  - `BallState` retains `id`, `color` (Snooker compatibility), plus `int number = 0` (`0`=cue, `1..15` pool, `1..21` snooker), `BallGroup group`, `Vec3 pos`, `Vec3 vel`, `Vec3 angVel`, `Quat orientation`, `bool pocketed`, `bool inTable`, `int pocketIndex`, `double dropAnim`, `Vec3 pocketEntryVel`.
- **`ShotTelemetry`:**
  - Pre-allocated `void reset()` (clears without freeing capacity).
  - Fields: `int firstHitBallId = -1`, `std::vector<int> pocketedBallIds`, `std::vector<ImpactEvent> events`, `uint32_t objectBallsHitRailMask = 0`, `bool cushionHitAfterFirstContact = false`, `bool cueBallPocketed = false`, `bool touchingBallMoved = false`, `bool ballOffTable = false`, `double simulatedSeconds = 0.0`, `bool timedOut = false`.

### 2. Physics ↔ Geometry & Interpolation (`src/core/table_geometry.hpp`, `src/core/physics_solver.hpp`)
- `TableGeometry`:
  - `explicit TableGeometry(const TableSpec& spec = TableSpec::joyQ8Heyball());`
  - Exposes `rails()`, `knuckles()`, `throatWalls()` (angled pocket jaw walls), `pocketBackArcs()`, `pockets()`.
  - Racks: `createHeyballRack(uint64_t seed = 1)`, `createNineBallRack(uint64_t seed = 1)`, `createSnookerRack()`, `createStandardRack()` (alias for Snooker rack or mode-specific), `createPracticeDrill(int idx)`.
  - Validation: `isInsideD`, `clampToD`, `isBehindHeadString`, `clampBehindHeadString`, `isValidTablePosition`, `isPositionFree`, `findValidCueBallSpot(bool behindHeadString, bool inD, const TableState&)`.
- `PhysicsSolver`:
  - `static constexpr double kFixedDt = 1.0 / 240.0;`
  - `void stepFixed(TableState& state, ShotTelemetry& telemetry, int touchingBallId = -1, Vec2 touchingInitPos = {}) const;` (steps exact `kFixedDt` with swept TOI CCD + interleaved projection + pocket throat/drop + NaN sanitizer).
  - `void step(TableState& state, double dt, ShotTelemetry& telemetry, int touchingBallId = -1) const;` (preserved compatibility wrapper stepping in fixed chunks).
  - `ShotTelemetry simulateShotToRest(TableState& state, const ShotInput& shot, int touchingBallId = -1, double maxSimSeconds = 35.0) const;`
  - `static TableState interpolate(const TableState& prev, const TableState& curr, double alpha);` (linear `pos`/`dropAnim` + shortest-arc `Quat::slerp`).

### 3. Multi-Mode Ruleset & MatchController (`src/core/ruleset.hpp`, `src/core/match_controller.hpp`)
- `enum class GameRulesetType { Heyball = 0, NineBall = 1, Snooker = 2, ChineseNineBall = 3, AmericanEightBall = 4 };`
- `enum class PlayMode { FreePractice = 0, Local2Player = 1, VsAI = 2 };`
- `enum class AIDifficulty { Easy = 0, Medium = 1, Pro = 2 };`
- `enum class TableSizeOption { JoyQ8_9ft = 0, WPBSA_12ft = 1 };`
- `enum class TurnPhase { PlaceCueInD, BallInHandBehindHeadString, BallInHandAnywhere, Aiming, Simulating, PushOutDecision, FoulDecision, FrameOver, MatchOver };`
- `struct MatchConfig { GameRulesetType ruleset = GameRulesetType::Heyball; PlayMode playMode = PlayMode::Local2Player; AIDifficulty aiDifficulty = AIDifficulty::Medium; TableSizeOption tableSize = TableSizeOption::JoyQ8_9ft; int bestOfFrames = 3; bool shotClockEnabled = false; double shotClockSeconds = 45.0; uint64_t rngSeed = 42; };`
- `MatchController`:
  - `void startMatch(const MatchConfig& cfg);`
  - `void update(double frameDt);` (handles fixed-step physics accumulator, render interpolation, shot clock countdown, the computer's turn, replay recording).
  - `AITurn aiTurn() const; void skipAIWait();` (what the computer is doing with its cue right now, for the renderer and HUD)
  - `const TableState& renderTable() const;` (interpolated pose for rendering), `const TableState& table() const;` (authoritative physics pose).
  - `bool executeShot(const ShotInput& shot);`
  - `void requestShotClockExtension();`
  - `void applyPushOutChoice(bool playFromHere);`
  - `void applyFoulChoice(FoulChoice choice);`
  - `void applyBreakChoice(BreakChoice choice);` (Chinese 9-ball and American 8-ball, after a break that does not stand)
  - `int playerPoints(int player) const; std::array<int, 2> matchScore() const;` Rule sets that score points (`IRuleset::scoresPoints`) play to `MatchConfig::targetPoints`; the controller asks the rule set who breaks next and what conceding costs.
  - `MatchStanding standing() const; void resumeMatch(const MatchConfig&, const MatchStanding&);` (an unfinished match, kept by `src/app/moments/saved_match.*`; a field added to `RulesState` goes into `src/net/codec.cpp`, and then the version in `saved_match.cpp` goes up)
  - The lag for the break is a match of its own before the match: `startMatch(lagFor(cfg))` plays it by `LagRules` (`src/core/lag_rules.hpp`), and its `matchWinner()` chooses `MatchConfig::firstBreaker`.
  - `bool undoPracticeShot(); bool retryPracticeShot(); bool moveBallInPractice(int ballId, Vec2 xz);`
  - `const ReplayRecorder& replay() const; ReplayRecorder& replay();`

### 4. CLI Automation & E2E Contract (`src/app/main.cpp`)
Used by both `scripts/run_e2e.py` (E2E Testing Track) and visual preview capture:
- `--nomenu`: Launch directly into active match (skip start overlay).
- `--mode <8ball|8ball-us|9ball|9ball-cn|snooker>`: Initial ruleset (`8ball-us`: American 8-ball; `9ball-cn`: 9-Ball by the Chinese tournament rules) (`heyball` still works as an alias of `8ball`).
- `--play <2p|ai|practice>`: Play mode.
- `--quality <low|medium|high|ultra>`: Initial graphics quality preset. The scene draws into `renderer/scene_target.*`, whose size and MSAA follow the preset live (Low: 75% size, no MSAA); the UI is always full size.
- `--view <0|1|2|3|hero|cue|orbit|overhead|pocket|legs|side_elevated>`: Camera view/framing preset.
- `--width <int> --height <int>`: Initial window dimensions (default `1280×760`; E2E tests `1440×900` and `1280×720`).
- `--screenshot <path.png>`: Render deterministic frames and save PNG screenshot, then exit 0.
- `--lang <en|zh>`: Language for this run. Automated runs are in English unless told otherwise.
- `--pad <letters|shapes|swapped>`: Show the game as if that kind of controller were in use (for pictures).
- `--exercise <lesson1..7|drill1..12>`: Start in that part of Training. `--training-file <path>`: use this progress file.
- `--overlay opponent|opponent_hit|opponent_jump|opponent_pushout`: Play a career match on until the computer's turn is at that point (for pictures).
- `--overlay jump_foul` (with `--mode snooker`): Play a jump over the brown and stop at the foul.
- `--overlay winning_shot|match_result|career_result|match_point`: Play a match on to that moment (for pictures; combine with `--mode`, `--play ai --ai easy`). `--records-file <path>`: use this records file.
- `--overlay lag|lag_turn|lag_result`: The lag for the break, before the first roll, before the second, or with its result. Automated runs have no lag otherwise.
- `--overlay unfinished`: Play into the second rack and go back to the home screen, which offers the match. `--match-file <path>`: keep the unfinished match in this file.
- `--overlay update|update_loading|update_failed`: The home screen with a newer version beside the name.
- `--overlay cues`: The Cues screen. `--cue <style>[:play|break|jump|snooker]`: the cue on show there, or in the player's hand at the table, owned or not (`porcelain:jump`).
- `--overlay card|card_back|card_backgrounds|card_titles|card_balls|card_entrances`: The My card screen. `entrance`, `friend_entrance`: the card before a match; `card_win` (with `--play ai`): beside the result.
- `--overlay store|store_gold|store_card|store_tables|store_sets|store_ask|store_short`: The Store screen, on each tab and with its small window, with some Chalk in hand. `--cloth <id>`: this cloth on the table. `--chalk-file <path>`: keep the Chalk in this file.
- `--overlay ranks|rank_home|rank_unfinished|rank_entrance|rank_up|rank_new|rank_lost`: The eight emblems; Ranked on the home screen, at the entrance and after a match. `--rank-file <path>`: keep the rank in this file.
- `--overlay opening|opening_break|opening_scatter|opening_eight|roll_eight|roll_nine|roll_gold|roll_red|circle_open|circle_close`: The opening and the ways from screen to screen, each at one moment.
- `--room plain|club|arena|loft|studio`: This room round the table, whatever the match (without it: `rooms/room_choice.hpp`).
- `--dev`: The test account, everything unlocked (`dev_account.hpp`; only in builds with `-DPOOL_DEV_ACCOUNT=ON`).
- `--overlay story|story_path|story_scene|story_choice|story_card|story_match|story_result|story_lost|story_ending|story_end`: The stories, page by page. `--story <1-6>`, `--chapter <1-7>`: which one. `--stories-file <path>`: keep them in this file, and the unfinished match in `--match-file` with `.story` added.
- `--e2e-stages "a,b"` (with `--e2e-suite`): Only these stages of the suite, e.g. `"cues,cues screen"`; several copies can run side by side.
- `--no-audio`: Do not initialize audio device (for headless CI).
- `--e2e-suite`: Run built-in automated GUI verification sequence (shader/context check, mode switching `Heyball -> 9-Ball -> Snooker -> Chinese 9-Ball -> American 8-Ball`, a weak break in Chinese 9-ball and American 8-ball and its choice, 4 camera modes + damped orbit sweep, live shot execution + ball displacement + turn transition, a match started, played and paused on a scripted controller, the computer's turn watched and skipped with a controller, a match won with its winning shot replayed and skipped, a lesson and a drill of Training played to their results, racks that pay Chalk once, things bought, used and tried from the store, a story from its first scene to its ending, borderless fullscreen toggle + resize viewport/ImGui sync, frame-pacing telemetry recording) and exit 0 on pass / non-zero on failure.
- `--telemetry-out <path.json>`: Write frame-pacing telemetry (`frame_count`, `p50_ms`, `p95_ms`, `p99_ms`, `max_ms`, `fixed_steps_total`, `viewport_checks`, `mode_checks`, `camera_checks`, `shot_checks`, `fullscreen_checks`) to JSON.
