# Player card

Part 2 of 4 (cues, **player card**, store, career stories). Approved by the owner on 2026-12-24 with the picks below; built the same day (docs/superpowers/plans/2026-12-24-player-card.md).

**Why:** a player should have something that is theirs, that shows what they have done, and that a friend sees online.

**Goals:** a card worth showing; most of it won or earned by playing; readable in three seconds before a match.
**Not in this part:** prices and buying (store), cards for computer rivals, photos, free-text titles, cards that change play.
**It has failed if** a title that claims skill can be bought, a player must wait for a card, or the card costs shot time.

## Decided by the owner
- Shape: the wide **club card**. The player's cue lies across it, title and ball at the top, name and figures below.
- Before a match it shows only name, title, ball and cue, large. Opened, it also shows figures.
- It moves at the **entrance** before a match and when the player **wins**; otherwise it is still.
- Titles that claim skill are **won, never sold**. Fun titles can be sold.
- **Only the player's own card.** A computer rival is a plain name beside it. Online, the friend's card shows too.

## My picks (change any of them)
- The picture on the card is a **ball**, not a photo or a face: nothing to upload, nothing rude, always fits the game.
- The card is **flat**, drawn like the menus, with a shine that crosses it. Not a 3D object.
- The cue on the card is always the one the player uses: the playing cue, or at snooker the snooker cue.
- The entrance takes 3 s and any key or button skips it. It plays once at the start of a match against the computer or a
  friend: not for each rack, a rematch, a continued match, a story (the player is the hero there), two players on one PC,
  Practice or Training. Off switch in settings.
- One item covers both moments: each entrance has its own short win flourish on the result screen.
- The **back of the card** shows how you play as a six-sided chart: potting, long shots, break, position, safety, nerve.

## What the player sees
A "My card" button on the home screen opens the card on the stage, with tabs below: Frame, Background, Title, Ball,
Entrance. Choosing an item puts it on the card at once. One not owned can be seen on the card but not used; it shows how it
is had. "Play entrance" and "Turn over" are beside the card. Pictures: `2026-12-24-card-*.png`.

**What there is at the start** (Chalk = earned coins, G = Golden Eights, see the store design)

| Part | Free | Earned with Chalk | Won | Golden Eights |
|---|---|---|---|---|
| Frame | Plain | Walnut 250, Rail 400 | Silver (City League), Gold (the Masters), Brass lamp (story) | Porcelain, Neon tube: 20 each |
| Background | Club red, Table green | Night blue 200, The rack 300, Chalk dust 300 | Spotlight 聚光 (all 60 career stars), First light (story) | Lantern street, City at night: 20 each |
| Ball | 1 to 15 | Six dots 150, Marble 250, Moon 250 | Snooker black (a break of 100+), Gold 8 (Grandmaster Yun), No number (story) | Porcelain: 20 |
| Entrance | Shine, Ball first | Chalk cloud 300, The break 400 | Crowned (Grandmaster Yun) | Neon flicker, Lanterns: 20 each |

**Titles, won only (gold on the card)**

| Title | For |
|---|---|
| Champion 冠军 | Beat Grandmaster Yun |
| Rack Runner 一杆清台 | In one visit: your seven and the 8, or at 9-ball all nine balls |
| Century Maker 破百 | A snooker break of 100 or more |
| Clean Hands 零犯规 | Win a match of best of 3 or longer without a foul |
| Big Gold 大金 | Score a 大金 in Chinese 9-ball |
| Giant Killer 巨人杀手 | Beat Pro, best of 3 or longer |
| Comeback Kid 逆转 | Win a match from two racks down |
| Straight Shooter 神准 | All 36 drill stars |

Each finished story gives one more. **Fun titles (white):** New Here (free); Night Owl, Chalk Thief, Loud Breaker, Just One
More (100); Table Hog, Lucky Bounce, Blames the Cloth, Undefeated Since Lunch (150).

**Figures.** Matches won in per cent, best run, snooker high break; a dash until there is one. They come from the records the
game already keeps, so matches against the computer; online matches are added from now on. Two players on one PC and story
matches do not count, neither here nor for titles.

**The name** is the one used online today. It can be typed on this screen too; until then the card says "Player" 玩家. The
scoreboard keeps saying "You".

**The back.** Each side of the chart runs from 0 to 100 and is worked out from the last 200 shots against the computer or a
friend: pots made; pots made from over 1.5 m; balls down on the break; balls per visit after the first; shots without a pot or a
foul after which the opponent does not pot; shots made at match point. The game keeps none of this per shot today, so the chart starts empty. A side with under 10 such shots is drawn as a dashed line. It is only information.

## Rules for the build
- Everything is drawn by the game; no new files beside the exe. Items are saved by fixed words, never by place in a list.
- "Does the player own this?" is asked in **one place** for every kind of item, cues included, so the store adds to it once.
- Titles already deserved are given at the first start, from the career, records and training files (Rack Runner, Big Gold,
  Clean Hands, Giant Killer and Comeback Kid were never kept, or only loosely, so they start from now).
- Online: the card is sent as item words with the name, never as text or pictures; an unknown word shows the plain item.
  The online version goes from 3 to 4. The entrance is over before the shot clock can start on either side.
- Names keep today's limit of 12 characters and must fit the card in both languages.
- Mouse, keyboard and controller; both languages; both manuals; no movement when the entrance is switched off.
- The figures for the back are worked out in the app from what a shot did. `src/core/` does not change.

## Approaches
1. **Flat, drawn by the game (my pick):** sharp at any size, nothing to download, works on Low, same look as the menus.
2. **A 3D card in the room:** catches the light, but small and hard to read, and heavy on weak laptops.
3. **Painted pictures:** richest look, needs an artist. The first way leaves room for a few painted backgrounds later.

## Tests
Each title is given exactly when it should be, and never bought; an old career gets its titles; no entrance where there should
be none; skipping; the off switch; the friend's card with unknown items; a 12-character Chinese name; the card at 1280 x 720;
damaged files; figures with no matches; each side of the chart from known shots; no memory taken during a shot.

## Left to the builder
How patterns are coded, exact timings inside the 3 s, what counts as an "easy pot", order of the strips, file names.
