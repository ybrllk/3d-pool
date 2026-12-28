# Playtest website and update button: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans, inline. Steps use checkbox syntax.

**Goal:** Testers get the newest game from the owner's own site, keep it new with one button, and post feedback there.

**Architecture:** GitHub's last job publishes `Black.Eight.exe` + `version.json` as a release. A Cloudflare Worker with
static files and one D1 database passes them on and keeps the wall. The game asks the Worker, downloads next to itself,
swaps and restarts; everything but the Windows calls is unit-tested without Windows.

**Tech stack:** C++20, WinHTTP, Catch2; Workers modules in plain JavaScript, D1, `node --test` + Miniflare, Playwright.

**Spec:** `docs/superpowers/specs/2026-12-28-playtest-website-design.md`

## Global constraints
- Site address `blackeight.barryhuong.com`, HTTPS only, the only host the game may ask.
- Repository `ybrllk/3d-pool`; releases only from pushes to `claude/wonderful-archimedes-2nlu2m`; tag `playtest-<n>`.
- Release files `Black.Eight.exe`, `version.json` = `{"number":12,"size":N,"sha256":"64 lowercase hex"}`.
- `POOL_RELEASE` (default 0 = never asks). Never together with `POOL_DEV_ACCOUNT`.
- An email never appears in anything the public can load.
- Comment 500, name 24, email 254 characters. Picture WebP/JPEG, at most 1600 px and 400 KB. 5 comments an hour a visitor,
  200 a day in all. Owner: 5 wrong passwords -> 15 minutes; signed in for 30 days. 24 comments at a time. Full at 90 %.
- Player-visible text English + Chinese; `chinese_text_check`, `branding_check` stay green; warning-clean.
- Nothing is pushed before the owner has seen the ball; nothing goes online before the owner's yes.

## Review focus
- A match started while the download runs: the match is never interrupted; the swap waits for a click at home.
- The game lies in a folder that cannot be written, or is called `Black Eight (1).exe`: playable, own name kept.
- Post pressed twice, or the line drops after Post: one comment, nothing typed is lost.
- A phone photo of 12 MP, or a file that is no picture: shrunk, or a plain message.
- Chinese and emoji: limits count characters as a person does, the database and pages show them right.
- GitHub down: `/version` still answers, comments still post, the game starts as fast as ever.

## Part 1: the game

### Task 1: The version answer and SHA-256
**Files:** create `src/app/update/{release,sha256}.{hpp,cpp}`, `tests/test_update.cpp`; modify `CMakeLists.txt`.
**Produces** (namespace `snooker::update`): `inline constexpr int kRelease`; `struct Release { int number; uint64_t size;
std::string sha256; }`; `std::optional<Release> parseRelease(std::string_view)`; `class Sha256 { void add(const void*,
size_t); std::string hex(); }`.
- [ ] Tests: the example line parses, also with spaces and other keys and in another order; refused: empty, cut off,
  number 0, negative, 1000000, 12.5, size 0, size above 300 MB, a hash of 63 or with capitals or `g`, more than 1 KB.
  SHA-256 of "", "abc", one million "a" (known values), and the same in uneven pieces.
- [ ] Red, implement, green, commit.

### Task 2: Download and swap
**Files:** create `src/app/update/{updater,swap}.{hpp,cpp}`; test in `tests/test_update.cpp`.
**Consumes:** Task 1. **Produces:**
```cpp
struct Web { virtual ~Web() = default;
  // The body in pieces; false on anything but a whole 200 answer, or when `piece` says stop
  virtual bool get(const std::string& path, double seconds, const std::function<bool(const char*, size_t)>& piece) = 0; };
struct Pc { virtual ~Pc() = default;
  virtual bool rename(const fs::path& from, const fs::path& to) = 0;
  virtual bool remove(const fs::path&) = 0;            // True when it is gone
  virtual bool start(const fs::path& exe) = 0; };      // True once the new game is on the screen
fs::path nextFile(const fs::path& exe);                // "Black Eight.exe.next"
fs::path previousFile(const fs::path& exe);            // "Black Eight.exe.previous"
bool swapIn(Pc&, const fs::path& exe);
enum class Stage { None, Offered, Loading, Loaded, Starting, Started, Failed };
struct Shown { Stage stage; int number; float done; };
class Updater { Updater(int current, fs::path exe, std::unique_ptr<Web>, std::unique_ptr<Pc>); ~Updater();
  void atHome(double now);  // Asks the first time and an hour later; tidies up after an update
  void press();             // Offered: loads. Loaded: starts the new one
  void goOn();              // Loaded -> Starting, when the player is still at home
  Shown shown() const; };
```
- [ ] Tests: newer is offered, same, older and unreadable are not; asked once, again after 3600 s, not at 3599 s; a file
  that is right becomes Loaded with the exact bytes in `.next`; cut off, one byte wrong, too long, unwritable folder ->
  Failed, no `.next` left, the exe untouched; swap leaves the new file under the old name; each of rename 1, rename 2 and
  start failing -> the old bytes under the old name and Failed; `.previous` removed later though the first try fails;
  asking or loading never blocks the caller; destroying it in the middle of a download returns.
- [ ] Red, implement, green, commit.

### Task 3: The Windows half
**Files:** create `src/app/update/windows_update.{hpp,cpp}` (stubs elsewhere), `tests/test_windows_update.cpp` (WIN32 only);
modify `CMakeLists.txt` (`winhttp`), `src/app/game_app.cpp` (first frame says "I am running").
**Produces:** `std::unique_ptr<Web> windowsWeb(std::string host, int port, bool secure)`, `std::unique_ptr<Pc> windowsPc()`,
`fs::path ownExe()`, `void sayRunning()`, `void openSite()`.
- WinHTTP, no redirects, status must be 200, `Content-Length` when given must be met. The new game says it is running
  by an event whose name comes in the environment (`POOL_UPDATE_EVENT`); 30 s, or its end, is a failure; a new game that
  did not answer is stopped before the names go back. Renames are tried for 2 s (virus scanners hold new files briefly).
- [ ] Tests, run by GitHub on Windows and here under wine: a small local HTTP server answers whole / 404 / cut off / late;
  a started copy of the test program that says it is running, one that ends at once.
- [ ] Red, implement, green, commit.

### Task 4: The ball on the home screen
**Files:** modify `home_model.{hpp,cpp}`, `menus.{hpp,cpp}`, `game_app.{hpp,cpp}`, `strings.hpp`, `e2e_suite.cpp`,
`launch_options.*`; create `src/app/update_play.cpp`; tests `test_gamepad.cpp`; manuals EN + 中文.
**Produces:** `kFocusUpdate = -10`; `stepHomeFocus(focus, down, tiles, card, update)`, `stepHomeChip(focus, right,
cardButtons, update)`; `Menus::setUpdate(const update::Shown&)`; `MenuActions::update`; `--overlay update[_loading|_failed]`.
- The ball stands right of the name: the version as a ball, a green arrow badge, a ring while loading. Failed: the arrow
  points out of a box and a press opens the site. Loaded while at home goes on by itself; Loaded in a match waits for a press
  at home. While Starting the home screen takes no input, and everything is saved first.
- [ ] Focus tests (reached left of the language chip, only while it shows; down goes to the card or games).
- [ ] E2E stage `update` with a made-up Web and Pc: mouse, keys and pad press it; a match started while loading goes on;
  back home the ball waits; not shown in a match or when nothing is newer.
- [ ] Red, implement, green; pictures of the three states, both languages, both window sizes; commit.

### Task 5: The release job
**Files:** create `scripts/next_release.py`, `scripts/test_next_release.py`, `scripts/check_dlls.ps1`; modify the workflow,
`CMakeLists.txt` (ctest `release_check`), `README.md`, `TEST_INFRA.md`, `PROJECT.md`, `CLAUDE.md`.
**Produces:** `decide(releases, head, is_ancestor, changed) -> int | None`.
- [ ] Tests: none yet -> 1; last 12 -> 13; a draft does not count and is cleared; same commit, older commit, nothing changed
  in `src assets cmake CMakeLists.txt` -> none; other releases in the list are ignored.
- [ ] Job `release`: needs all others, `contents: write` for this job only, one at a time, draft first, public last;
  checks no extra DLLs and that `--dev` is refused (exit 64).
- [ ] Commit. Show the owner the ball. **Push only after their yes**, then watch the first release appear.

## Part 2: the site (`site/`)

### Task 6: Worker, version and download
**Files:** `site/{package.json,wrangler.toml,schema.sql}`, `site/worker/{index,release,http}.js`, `site/test/{setup,release.test}.js`.
**Produces:** `GET /version`, `/download` -> 302 `/download/<n>`, `/download/<n>` (streams, `Black Eight.exe`).
- [ ] Tests: three values pass through; GitHub down -> the last known; never known -> 503; the file is asked by number;
  missing -> 503 page "Try again in a minute"; bad numbers -> 404; every answer has the strict policy and `noindex`.

### Task 7: Wall and posting
**Files:** `site/worker/wall.js`, `site/test/wall.test.js`.
**Produces:** `GET /api/wall?before=<id>` -> `{paused, pictures, comments:[{id,name,text,version,picture:[w,h]|null}], more}`;
`GET /picture/<id>`; `POST /api/comments` JSON `{key,text,name,email,picture?:{data,w,h},site}` -> 201 `{comment}` or
`{error}` of `text email picture big hour day paused room origin`. `key` = one per filled-in form: the same key twice is one comment.
- [ ] Tests: each limit at and one above; characters counted as people do; HTML stays text; wrong content refused; robots'
  field looks accepted and stores nothing; 6th in an hour, 201st in a day; pausing; 90 %; hourly tidy-up forgets addresses
  after a day; no `@` in any public answer; another site's page cannot post.

### Task 8: The owner's side
**Files:** `site/worker/owner.js`, `site/test/owner.test.js`.
**Produces:** `POST /api/owner/in`, `GET /api/owner/state`, `POST /api/owner/pause`, `DELETE /api/owner/comments/<id>`,
`DELETE /api/owner/testers/<id>`. Secret `OWNER_PASSWORD`; without it nobody gets in.
- [ ] Tests: every route refused without the cookie, with a changed or old one; 5 wrong -> 15 minutes, also for the right
  one; a new password signs out; deleting a comment keeps the tester, deleting a tester keeps the comments.

### Task 9: The table, the invitation, the download
**Files:** `site/public/{index.html,site.css,_headers}`, `site/public/js/{table,break,invite,balls,words}.js`, fonts, step photos,
`site/test/page.mjs` (Playwright, desktop + phone).
- Mock-up `table.html` is the guide. The break is worked out once at load, 1/480 s steps.
- [ ] Checks: invitation once, skipped by key or click, still with reduced motion; the ball downloads and breaks; phone
  shares or copies; no request to another host; no script or style inside the page.

### Task 10: The form, the wall, the big photo, two languages
**Files:** `site/public/js/{form,wall,picture}.js`.
- [ ] Checks: click, drop, paste; 12 MP photo shrunk below 400 KB; not a picture -> words; failed post keeps everything;
  double press posts once; the photo flies to the first place; Esc, click and Back close the big photo; 24 then more;
  中文 remembered; email remembered in the browser; keyboard alone can do all of it.

### Task 11: The owner's page
**Files:** `site/public/owner.html`, `site/public/js/owner.js`.
- [ ] Checks: sign in, bin asks once, pause, tester list, Copy all, Save as a file (a leading `= + - @` is made harmless).

### Task 12: GitHub, pictures, review
- [ ] Workflow job `site` (node tests + pages), before `release`; `site/README.md`: run, test, put online.
- [ ] Whole test suite, full play-through, `$S/full.sh`; pictures of every page for the owner; a fresh reviewer for the whole
  range; fixes; commit. **Online only after the owner's yes** (check the name is free, create D1, upload, owner sets password).

### Task 13: After the owner's yes
- [ ] Put it online, try it from outside: page, `/version`, download compared with its hash, one comment posted and deleted.
- [ ] The owner's own PC: download, the real browser and Windows warnings (correct the photos after them), one update.
