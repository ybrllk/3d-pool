# Player Card Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to
> implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** a club card that is the player's own: made on a "My card" screen, shown at the entrance and at a win, seen by a friend online.

**Architecture:** what an item is, who owns it, which titles were won and how the player plays live in Raylib-free code
(`src/app/items/`, `src/app/card/`, in `pool_app_logic`, unit-tested). A painter there makes the card's picture on the CPU; one
app-only file puts it on the screen, tilted, turned and with its effects. The screen, the match and the online line only ask those.

**Tech Stack:** C++20, Raylib 5.5 (GL 3.3), Dear ImGui 1.91.6, Catch2 3.7.1, CMake.

**Spec:** `docs/superpowers/specs/2026-12-24-player-card-design.md` (pictures beside it)

## Global Constraints
- `src/core/` does not change. Looks only. Nothing is allocated or painted while a shot is rolling.
- Everything is drawn by the game; no new files beside the exe. Items are saved by fixed words, never by place.
- "Does the player own this?" is asked in one place (`items::has`), cues included.
- Titles that claim skill are won, never sold: such an item never needs Chalk or Golden Eights.
- Online: item words with the name, never text or pictures; an unknown word shows the plain item; version 3 -> 4.
- The entrance takes 3 s, any key or button skips it, and it is over before a shot clock starts.
- Names: 12 characters, both languages. Every label through `tr`/`trf`; no real maker's name.
- Mouse, keyboard and controller. No warnings (GCC `-Wall -Wextra -Wpedantic`, MSVC `/W4`). A Catch2 test with each change.
- Commit locally; push only after the owner has seen pictures and agreed.

## Review Focus
1. A rack is restarted from the pause menu until it goes well: no title comes from that match. (Task 2)
2. The match is left in the middle of a visit and continued another day: a clearance or a comeback still counts. (Task 2)
3. An unfinished match saved by the version before this one still opens. (Task 2)
4. The friend's card words are rubbish, empty or 200 characters long: the plain card, no crash. (Task 6)
5. A press that skips the entrance does nothing else: no shot, no menu, no aim jump. (Task 5)

## Files
| File | Holds |
|---|---|
| `src/app/items/ownership.{hpp,cpp}` | How a thing is had, and whether the player has it |
| `src/app/card/card_items.{hpp,cpp}` | The items of the five parts, their words |
| `src/app/card/titles.{hpp,cpp}` | Follows a match for titles and shots |
| `src/app/card/how_you_play.{hpp,cpp}` | The last 200 shots and the six sides |
| `src/app/card/card_book.{hpp,cpp}` | `card.ini`: titles won and shots |
| `src/app/card/card_art.{hpp,cpp}` | The painter: card faces, frames, balls, the whole cue |
| `src/app/card/entrance.{hpp,cpp}` | When there is an entrance, and where the card is at each moment |
| `src/app/ui/card_model.{hpp,cpp}`, `card_view.{hpp,cpp}`, `card_screen.cpp` | The screen: words and places, the card on it, drawing |
| `src/app/card_play.cpp` | The part of `GameApp` about the card |
| `tests/test_card.cpp`, `test_card_titles.cpp`, `test_card_ui.cpp` | `[card]` |

---

### Task 1: Items, owning them, settings
**Interfaces, produced:**
```cpp
namespace snooker::items {
enum class How : uint8_t { Free, Boss, Stars, Deed, Chalk, Gold, Story };
struct Need { How how = How::Free; int value = 0; }; // Rival, stars, deed, or price
enum class Deed : uint8_t { Champion, RackRunner, Century, CleanHands, BigGold, GiantKiller, Comeback, StraightShooter };
inline constexpr int kDeeds = 8;
constexpr uint32_t bit(Deed d);
struct Holdings { const career::Progress& career; uint32_t deeds = 0; }; // The store adds what was bought
bool has(const Holdings&, const Need&);
std::string howToGet(const Holdings&, const Need&); // Empty once it is had
}
namespace snooker::card {
enum class Part : uint8_t { Frame, Background, Title, Ball, Entrance };  inline constexpr int kParts = 5;
struct Item { std::string_view id; text::Key name; items::Need need; };
std::span<const Item> itemsOf(Part);
int itemIndex(Part, std::string_view id);            // 0 (the plain one) for an unknown word
using Look = std::array<int, kParts>;
Look known(Look);  Look usable(const items::Holdings&, Look);
bool isSkill(int title);                             // How::Deed (later: Story)
}
AppSettings: card::Look card{};  bool entrances = true;   // [card] frame= background= title= ball= entrance= ; entrances=
```
`cues::Style` holds an `items::Need` in place of `how/boss/stars`; `cues::owned` and `cues::howToGet` ask `items::has`.
Items, prices and needs are exactly the spec's two tables. First of each part: `plain`, `red`, `newhere`, `8`, `shine`.
- [ ] Tests (fail first): every id unique within its part and every first item free; every spec row present with its need and
  price; no title with `How::Chalk` is a skill title and no `Deed` title has a price; `has` for each `How` (Chalk, Gold, Story: never yet);
  `usable` puts back the first item for what is not owned; settings round trip by word, an unknown word gives 0, `entrances` kept.
- [ ] Implement; strings in both languages; move cues over; all `[cues]` tests stay green. Commit.

### Task 2: Titles, shots and their file
```cpp
namespace snooker::card {
struct Shot { bool tried, made, far, breakShot, matchPoint, first, last; int balls; enum class Reply : uint8_t { None, Pending, Held, Potted } reply; };
class ShotLog { void add(Shot); void reply(bool potted); int size() const; const Shot& at(int) const; }; // 200, fixed memory
enum class Side : uint8_t { Potting, Long, Break, Position, Safety, Nerve };
struct Score { int value = 0; int shots = 0; bool known() const { return shots >= 10; } };
std::array<Score, 6> howYouPlay(const ShotLog&);
class Watch { void begin(const MatchController&, int seat); uint32_t observe(const MatchController&, const moments::MatchStats&, const moments::News&, ShotLog&);
              void restarted(); template <class A> void fields(A&); }; // Returns the deeds just done
struct Book { uint32_t deeds = 0; ShotLog shots; };
uint32_t adopt(Book&, const career::Progress&, const moments::Records&, const training::Progress&); // What is new
std::string serializeBook(const Book&);  std::optional<Book> parseBook(std::string_view);  saveBook / loadBook / bookFile
}
```
How each side is worked out (0 to 100):
| Side | Shots it looks at | Share that counts |
|---|---|---|
| Potting | not a break; potted, or the first ball hit was sent within 5 degrees of a pocket | potted fairly |
| Long shots | the same, white to ball plus ball to pocket over 1.5 m | potted fairly |
| Break | breaks, not at snooker | balls down fairly, two or more = 100, one = 50 |
| Position | fair pots that did not end the rack | the next shot potted too |
| Safety | no pot, no foul, not a break | the other player did not pot next |
| Nerve | a try at a pot, either player at match point | potted fairly |

Deeds: Rack Runner = the rack won by the player's own pot, with none of the balls it takes (own seven and the 8; at 9-ball 1 to 9)
down before that visit. Clean Hands = best of 3 or longer (or a points match) won with 0 fouls. Giant Killer = Pro, not a career
rival, best of 3 or longer. Comeback = two racks behind at some point, not in a points match. Big Gold = `RackResult::BigGold`.
Century = highest break >= 100. A match with a restarted rack gives none. `SavedMatch` gets the `Watch` at the end of its file,
read only if there is anything left, so an older file still opens. `records` also books online matches.
- [ ] Tests: each deed given and each near miss not (six of seven; a ball already down; best of 1; foul; rival with Pro strength;
  one rack behind); restarted; watch survives pack/unpack; a file of today's format opens; each side from known shots; under ten
  is unknown; the 201st shot pushes out the first; damaged, cut-off and missing files; `adopt` from an old career; no allocation in `observe`.
- [ ] Implement, wire into `trackMatch`, `keepMatch`, `resumeSavedMatch`, restart, online; toast "New title: {0}". Commit.

### Task 3: The painter
```cpp
struct Face { int frame, background; };
Picture paintFace(Face, int width);   // Frame and background, round corners, 560:353, clear outside
Picture paintBall(int ball, int size); // Lit, without its number
int ballNumber(int ball);              // 1..15, 8 for the gold one, 0 for none
Picture paintCue(int style, cues::Type, int width); // The whole cue from the side, lit, tip on the left
```
Shapes and colours follow `$S/plans/kit.js` (the approved pictures).
- [ ] Tests: size and clear corners; each frame, background and ball differs from every other; the text's places (title, name,
  figures) keep a contrast of at least 3:1 with white on every background; the same twice; a 1024 px face under 60 ms.
- [ ] Implement; look at a sheet of all of them beside `2026-12-24-card-looks.png`. Commit.

### Task 4: The "My card" screen
Layout as `2026-12-24-card-screen.png` without the coins. Left/right: item, up/down: part, T / X: turn over, E / Y: play entrance,
Enter / A: change the name. An owned item is on the card and saved at once; another shows on the card with how it is had.
Home: a "My card" chip between the language and Cues. The back as `2026-12-24-card-back.png`, unknown sides dashed.
```cpp
struct CardFigures { std::string won, bestRun, highBreak, matches, matchesWon, cleared; }; CardFigures figures(const moments::Records&); // A dash for none
CardLayout cardLayout(float w, float h, float s, float scroll);  CardView cardView(const items::Holdings&, const card::Look&, card::Part, int shown);
void CardView::draw(ImDrawList*, const ImGuiRaylibBackend&, const CardFace&, const CardPose&); // app only
```
- [ ] Tests: everything on the screen and apart at 1280x720, 1024x576 and 2560x1080; a 12-character Chinese and Latin name fits
  beside the figures; dashes; stepping parts and items; home chips in a row and apart in both languages.
- [ ] Implement; in-game stage `card` (mouse, keys, controller, name, turning over, saved); overlay pictures `card`, `card_back`. Commit.

### Task 5: Entrance and win
```cpp
inline constexpr double kEntrance = 3.0;
enum class Begins : uint8_t { New, Rematch, Continued };
bool hasEntrance(const MatchConfig&, Begins, bool online, bool switchedOn);
struct CardPose { float x, y, scale, tilt, alpha, shine; }; // x, y in card widths from its place
CardPose entrancePose(int entrance, double t);  CardPose winPose(int entrance, double t);
```
Before the lag, not after it. The match, its clock and the computer stand still offline. The first press ends it and is used up.
Beside the result when the player won; the panel moves right, the card is still when entrances are off. Switch in settings.
- [ ] Tests: the table of when; pose starts out of sight and ends at rest for every entrance; in game: skip by key, mouse and
  pad without a shot; off switch; none after a rematch, a continued match, practice, training or two players; clock untouched.
- [ ] Implement; pictures `entrance`, `card_win`. Commit.

### Task 6: Online
`FriendMatch::setCard(CardWords)`, `friendCard()`; `using CardWords = std::array<std::string, 5>`, at most 24 bytes each, sent in
Hello. `kOnlineVersion = 4`. Both clocks are held for the first 3 s of the first match, whatever each player skips.
- [ ] Tests: words arrive; rubbish, empty and long ones give the plain card; the clock does not run for 3 s on either side, and
  does in a rematch; an entrance ends when the friend plays. Two cards at the entrance (`friend_entrance`). Commit.

### Task 7: Checks and papers
- [ ] Both manuals, Controls sheet, PROJECT.md, spec marked built; fonts and `docs/chinese_text.md` re-made; new gallery picture.
- [ ] All unit tests, all in-game stages at both sizes, Windows build and tests, time to paint and memory. Fresh review; fixes. Commit.
