# Black Eight

A native C++20 / OpenGL 3.3 billiards simulator: **8-Ball** and **9-Ball**, each by
Chinese (8-Ball's default) or American rules, and **Snooker** (full-size 12-ft table), each on a tournament table of its own kind. It ships as a
single standalone `3d-pool.exe` (no DLLs) and a Linux `3d-pool` binary.

"Black Eight" is a working title. The name lives in `src/app/branding.hpp`. This is an independent
game, not affiliated with or endorsed by any table maker, federation or tour.

**Player's guide:** [English](docs/MANUAL.md) · [中文](docs/MANUAL.zh.md)

## Highlights
- **Physics:** deterministic 1/240 s fixed step in double precision with swept time-of-impact
  collisions (no tunnelling on full-power breaks). In a rack or a tight cluster every ball
  pushes on its neighbours at once (elastic Hertz contact), so breaks spread the way real
  ones do. It models screw, stun, follow and side;
  sliding-to-rolling; cut and spin throw; squirt and swerve; cushion nose height; pocket
  jaws; and a rounded slate edge that lets a ball on the lip roll into the hole.
- **Pocket sizes** (start menu, `--pockets`): Standard is the default, the WPA pool cut
  (4.5 in corners, 5 in sides, straight facings narrowing into the pocket). Club is 100/108 mm.
  Pro is the tight 85/88 mm Chinese tournament cut with rounded jaws. American 8-ball and 9-ball have their own 50 by 100 in
  table with blue cloth: 4.5/5 in, 4.25/4.75 in, and 4/4.5 in for Pro.
- **Rules behind one interface:**
  - **Chinese 8-Ball:** groups and an open table, kitchen ball-in-hand after break fouls, a called
    pocket on the 8 (it follows the aim line; `Q` changes it), and an optional 45 s shot clock
    with one 30 s extension.
  - **American 8-Ball:** the same groups and called 8 on the American table, with its own break: after a weak one the
    opponent chooses, and an 8 potted on the break goes back on its spot or the breaker breaks again.
  - **9-Ball:** American rules (push-out and three-foul loss) or Chinese tournament rules: first to
    20, 30, 50 or 100 points, with 大金 Big Gold (10), 小金 Small Gold (7) and 普胜 Win (4), a point
    to the opponent for each foul, and a break that must send enough balls back up the table.
  - **Snooker:** free ball, foul and a miss, re-spotted black, touching ball, and a foul for jumping over a ball.
- **Career:** twenty rivals over four stages, each with a style and a strength of their own; beat one
  to meet the next. Up to three stars per rival, and every boss beaten opens a new cloth and cue.
  Progress is kept in `career.ini` next to the settings, with a backup.
- **Stories:** six short ones in the career, each with a hero, seven chapters, choices and two endings. They are data
  (`src/app/story/`, one file each): scenes in both languages and matches with a start, a clock, pockets or a limit on
  power of their own. Progress is in `stories.ini`, an unfinished match in `story.sav`.
- **Cues, player card and store:** twenty-four cue styles in four types, and the player's own card. Playing earns Chalk
  (`src/app/store/`, kept in `chalk.ini`), which buys looks in the store: cues, parts of the card, cloths and sets.
  Nothing in it changes how the game plays, and nothing is random. Items for Golden Eights wait for the Steam version.
- **Ranked:** a computer opponent as good as the player's rank (`src/app/rank/`, kept in `rank.ini`): eight tiers, points for a
  win or a loss, no second try at a rack, and an unfinished match that has to be finished first (`ranked.sav`).
- **Opening and transitions:** a press breaks the rack at the start, by the game's own physics (`src/app/opening/`), and
  screens give way to a rolling ball or a circle. One setting, "Screen animations", turns all of it off.
- **Rooms:** five (`src/app/rooms/`), and every kind of match has its own: the arena for ranked matches, the club against the
  computer, for two at one PC, online and in the stories, the loft for practice, the studio for training, and in the career from the club up to
  the arena. The pause menu picks another one, for that kind of match or for all. The arena is modelled in Blender with its light saved
  in it (`tools/room-model`); its screens show the names and the score of the match.
- **Room sound:** a crowd that talks, hushes for a shot and claps, and two pieces of music, all synthesised by the game
  (`src/app/audio/room_synth.*`). Off until turned up in the settings.
- **Training:** seven lessons (aim, stop, draw, follow, side spin, the safe circle, jump shots) and twelve drills with
  up to three stars each. Progress is kept in `training.ini`, in the same way.
- **Computer opponent:** its cue lines up, takes practice strokes and hits in view, quicker on easy shots and at each
  rival's own pace. From Medium up it uses side spin, jumps over a ball in its way, and calls push-outs in American
  9-ball. `Space` skips the wait.
- **Match moments:** the winning shot again in slow motion (skippable, with an off switch), both players' figures at the
  end of a match, big moments called out, a match point sign, and the player's records in `records.ini`.
- **Who breaks:** a lag, as in a tournament (`src/core/lag_rules.*`), whose winner chooses, in every mode and in the career.
  `N` tosses a coin instead, and a setting turns it off. Online matches still draw at random.
- **Continue match:** an unfinished match (against the computer, career included, or two players here) is saved after every
  shot in `match.sav`, and the home screen offers to go on with it.
- **Online:** play a friend with a six-character room code. For now both PCs have to be on one network; `pool-relay` is the
  small server that room codes need across the internet ([docs/RELAY.md](docs/RELAY.md)). The friend's cue is seen live, a
  lost connection waits two minutes, and both PCs work out every shot alike.
- **Play modes:** Local 2 Player, vs AI (Easy / Medium / Pro), and Free Practice (set up any position, undo, retry,
  Ctrl+drag any ball, and six saved positions, also from the middle of a match).
- **Table and room:**
  - Chinese table: 2540 × 1260 mm play area, polished red rails with 18 sights, a silver band over a red panel,
    six gold legs, white leather pockets.
  - Snooker table: full size, dark red rails over a gold band, eight fluted gold legs, leather pockets.
  - American table: black with metal round the rail, blue cloth, straight-cut pockets.
  - All three are modelled in Blender (`tools/table-model`); Low shows simpler ones.
  - Each room has its own lamp and light; the cloth is lit equally well in all of them.
- **Rendering:** a unified PBR shader (rect area light, clearcoat balls, cloth sheen, soft ball
  shadows). **Ultra** adds HDR bloom and FXAA.
- **"Ball colours" interface:** flat blocks in the colours of the balls, with its own typefaces.
  - Home: a column per game over a bar of options. Click an option for the next value, right-click
    for the one before; arrow keys and `Enter` work too.
  - Top centre: a pill per player (score, name, balls left) around the shot clock or the ball on.
    Whole-table views frame the table inside the space the HUD leaves, so no pocket is covered.
  - Top right: the menu button, plus Undo / Retry / Push-out / +30 s only when they apply.
  - Rule banners show for 3 s and fade. The control hint fades after your first three shots.
  - Toasts, foul / push-out / frame-over decisions, and instant replay at 0.5× / 1×.
- **Light on old PCs:** Low draws the 3D scene at 75% size without edge smoothing and keeps the
  text sharp; quality changes apply at once. The frame rate drops in menus and in the background.
- **Cameras:** `1` Cue Aim, `2` Free Orbit, `3` Top-Down, `4` Shot Follow. Mode changes are smooth.
  - In Cue Aim a shot and the opponent's turn are shown by a TV camera high behind one end, with cuts in and out.
  - With the TV camera off, Cue Aim rises over the whole table after the strike, facing down the shot line, and glides back to aiming once the balls stop.
  - Each ball leaves a fading trail on the cloth.
  - All three can be switched off in the pause drawer.

## Controls
| Action | Mouse / touchpad | Keyboard |
|---|---|---|
| Aim | Move the mouse (Cue Aim: cursor hidden, turn a full 360°) or point at the cloth (Orbit / Top-Down) | — |
| Show the cursor (spin dial, HUD buttons) | — | Hold `Alt` |
| Micro-aim (also while pulling back) | Scroll | `←` / `→` (`Shift` = 0.15× precision) |
| Cue elevation (25° or more and a firm stroke jumps the ball) | `Shift` + scroll | `↑` / `↓` |
| Stroke (Pull-Back & Release) | Hold LMB, pull back, release | `Space` toggles stroke mode for touchpads |
| Cancel the stroke | RMB, `Esc` or the on-screen button | `Esc` |
| Tip offset (spin) | Drag the spin dial | `W` `A` `S` `D` |
| Orbit / zoom the camera | RMB drag / `Ctrl` + scroll | `C` cycles views |
| Replay · Undo · Retry | Esc menu · HUD (practice) | `R` · `U` · `T` |
| Skip the wait on the computer's turn | — | `Space` |
| Balls roll 3x faster (same result; not online) | — | Hold `Space` |
| Push-out · Shot clock extension | HUD, when they apply | `P` · `E` |
| Change the called pocket (8-Ball) | — | `Q` (`Shift`+`Q` goes back) |
| Aim assist (Full / Short / Pro) | — | `Tab` |
| Borderless fullscreen | Esc menu | `F` / `F11` / `Alt`+`Enter` |
| Pause drawer (settings) · Controls · Mute | Menu button · Esc menu | `Esc` · `H` · `M` |

**Controller:** everything can be played without a mouse. Right stick aims, left stick
moves the camera, the left trigger pulls the cue back and the right trigger shoots. The hints and menus show the buttons
of the controller in use; the full layout is in the player's guide and under Controls → Controller.
Your own shots are felt as a light tap, and a power break as a strong one (Windows; there is an off switch).

The aim line plays the stroke you have set up to the first contact: the ghost ball, the object
ball's line and the cue ball's line include throw, squirt and swerve for the current spin at
a firm pace, and it stays still during the backswing. Line the object ball's line up with the pocket.

Velocity Push-Through stroking, sensitivities, frame rate cap, camera smoothing and field of
view are in the pause drawer. They are saved in your user
folder (`%APPDATA%\3d-pool\settings.ini` on Windows, `~/.config/3d-pool/settings.ini` on Linux) with
a backup beside them. An older `3d-pool.ini` in the working directory is picked up once.

## Building

### Linux (app + Catch2 + E2E tiers)
```bash
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DPOOL_BUILD_E2E_TESTS=ON
cmake --build build-linux --parallel
ctest --test-dir build-linux --output-on-failure
```
Raylib needs the usual X11 / GL headers (`libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev
libxi-dev libgl1-mesa-dev`). For core and unit tests only, add `-DSNOOKER_BUILD_APP=OFF`.

### Test account
Built with `-DPOOL_DEV_ACCOUNT=ON`, `3d-pool --dev` starts an account in which every cue, cloth and card item is owned, every rival
and chapter is open and there is Chalk to spend. It has files of its own (`test-account` in the settings folder), so real progress
is not touched. The Windows download made by GitHub has it, with a file to double-click. **Leave it out of a build for sale.**

### The testers' version
Testers get the game from the owner's playtest site (`docs/superpowers/specs/2026-12-28-playtest-website-design.md`). When all checks of a push
to the development branch pass and something in the game has changed, the last job on GitHub builds it with
`-DPOOL_RELEASE=<number>`, without the test account, and publishes it as release `playtest-<number>` (`scripts/next_release.py`).
Only that build asks the site for a newer version and shows the ball beside the name (`src/app/update/`). Numbers only go up: mend a bad version with a newer one.

### Windows `.exe` cross-compile from Linux (MinGW-w64, fully static)
```bash
cmake -S . -B build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win --parallel
# Output: build-win/3d-pool.exe
```

### Windows native (MSVC, static CRT)
```powershell
cmake -S . -B build-win -DCMAKE_BUILD_TYPE=Release
cmake --build build-win --config Release --parallel
ctest --test-dir build-win -C Release --output-on-failure
```

## Command line
```
3d-pool [--nomenu] [--mode 8ball|8ball-us|9ball|9ball-cn|snooker]
        [--play 2p|ai|practice] [--ai easy|medium|pro] [--quality low|medium|high|ultra]
        [--view 0..3|hero|cue|orbit|overhead|pocket|side_pocket|legs|side_elevated]
        [--width N --height N] [--screenshot out.png] [--no-audio]
        [--e2e-suite] [--telemetry-out t.json] [--settings file.ini] [--overlay pause|controls]
        [--pockets pro|club|standard] [--table-style tour|xframe] [--seed N]
        [--lang en|zh] [--pad letters|shapes|swapped]
```
Every match gets its own racks; `--seed N` repeats one. `--pad` shows the game as if that kind of controller were in use.

`--e2e-suite` runs the built-in GUI checks: viewport sync, mode switching, the four cameras, a
real stroke-driven break with replay, a match started and played on a controller, and fullscreen/resize. It writes frame-pacing telemetry
and exits non-zero on any failure.

## Verification
- `scripts/run_all_tests.sh`: build, Catch2 (physics, rules, camera, stroke, audio, UI), E2E
  tiers 1–4, AI soak, and headless GL E2E at 1440×900 and 1280×720.
  - `--previews DIR` also captures the 15-shot PNG gallery.
  - `--windows` also cross-compiles `3d-pool.exe` and audits its DLL imports.
- `python3 scripts/run_e2e.py --capture-previews DIR`: the GL E2E and preview gallery on their own.

See `PROJECT.md` for milestones and interface contracts, and `TEST_INFRA.md` for the test plan.

The interface uses Bowlby One, Rubik, Douyin Sans and Noto Sans SC, all under the SIL Open Font License 1.1. The fonts and
their licences are in `assets/fonts`; `scripts/embed_fonts.sh` builds them into the executable.

## Languages

English and Simplified Chinese, switched on the home screen or in the pause menu. The first start follows the system;
`--lang en|zh` overrides it for one run. All the text is one table, `src/app/text/strings.hpp`:

- A screen names its text by the English (`tr("Resume")`); a label missing from the table does not compile.
- After changing any Chinese, run `scripts/subset_fonts.py` (it cuts the fonts down to the characters used; its first
  lines say where to get the full fonts), `scripts/embed_fonts.sh` and `scripts/check_chinese_text.py --write`.
- `docs/chinese_text.md` lists the two languages side by side for a Chinese reader to check.
