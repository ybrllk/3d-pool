# Cues: styles and four types

Part 1 of 4 (cues, player card, store, career stories). Each part gets its own design.

**Why:** give players something to win, collect and show, and give the store something to sell. The game is a paid
game (about $5 to 10), so nobody may feel they paid for less than a whole game.

**Goals:** a cue that is worth looking at; four kinds of cue as in real life; a base on which the kinds can later play
differently. **Not in this part:** prices, coins, buying, Steam, the player card, stories.
**It has failed if** a bought cue plays better than a free one, a cue clips through a ball, or the game picks up the
wrong cue at the wrong moment.

## Decided by the owner
- Four types: playing, break and jump cues for pool, and a snooker cue. For now they **only look different**; later they
  will play differently.
- Six families, twelve styles, as drawn in `2026-12-24-cue-styles.png`.
- Each cue is had on its own, or the set of four in a style for less.
- The game draws the patterns; there is room for a few painted ones later.
- The store will be the "showroom" layout (`2026-12-24-store-showroom.png`): one big item, a strip of small ones
  below.
- Two coins: one earned by playing, one only bought through Steam. Premium items cost only the second.
- The drawn cue never goes through a ball, and all names are invented.

## What the player sees
**The styles.** House cue is free, all four types. The store column is how a style will be had once the store exists.

| Style | Family | How |
|---|---|---|
| House cue 公杆 | - | Everyone has it |
| Blue stain 蓝染, Honey maple 蜜枫 | Club | Earned coins |
| Harbour | Club | Beat The Landlord (as today) |
| Rosewood | Club | Beat Captain Sable (as today) |
| Ember 余烬 | Classic | Bought coins |
| Jade 碧玉 | Classic | Earned coins |
| Glacier 冰川 | Modern | Earned coins |
| Carbon | Modern | Beat Thunder Brandt (as today, new look) |
| Blue porcelain 青花瓷, Red lacquer 朱漆 | Eastern craft | Bought coins |
| Night drive 夜行, Voltage 电光 | Neon | Bought coins |
| Orchid 兰花 | Royal | 40 career stars (three against every rival until the Golden dragon came) |
| Champion's crown 王者之冠 | Royal | Beat Grandmaster Yun (was "Champion's gold") |

| Golden dragon 金龙 | Eastern craft | Three stars against every rival: the hardest to get. Asked for by the owner on 2026-12-24 |

Added in the polish round of 2026-12-24:

| Style | Family | How |
|---|---|---|
| River 河流 / Slipstream 疾风 | Classic / Modern | 200 Chalk each |
| Folded steel / Golden seams, Two koi / Stained glass | Modern / Eastern craft / Royal | 20 Golden Eights each |
| Deep space 深空 | Neon | Reach the rank Diamond |
| Firebird 火鸟 | Royal | Reach the rank Master |

With the eight of the polish round there are twenty-four, and fifteen need no money: at least three in five always will. A prize is always the whole set of four. Nobody loses a cue they have won.

The twelve look as in the drawing, except Carbon: the owner wants it all black forged carbon, the shaft too. The Golden dragon
is red lacquer with a gold dragon wound from the handle over the joint onto the shaft. The three it does not show are plain, with no pattern but wood grain:

| Style | Handle | Rings | Wrap |
|---|---|---|---|
| House cue | dark ebony brown | gold | black |
| Harbour | navy blue | silver | near-black blue |
| Rosewood | red-brown | gold | dark red |

Gold and silver parts are metal. Neon is bright paint; nothing glows.

**The types**

| Type | Drawn as | Picked up |
|---|---|---|
| Playing | slim maple shaft, blue tip | Pool, unless one below applies; also the lag |
| Break | thicker shaft, hard off-white tip | The break shot of a rack, whatever the raise |
| Jump | 1.04 m long, blue tip | Pool, when the player's own raise is at or over the angle from which a stroke can jump |
| Snooker | slim ash shaft with grain, brass ring, small tip | Always at snooker |

The change is at once, without a key or a message. An automatic lift over a ball does not bring out the jump cue.

**Choosing them.** A "Cues" button on the home screen, and "Cues" in the pause menu in place of today's cue dots (the
cloth dots stay). It opens the showroom:

    Cues                                                        [Home]
      Blue porcelain
      Eastern craft                        (the cue, large, turning slowly)
      Playing cue
                                           [Try on table]  [Use this cue]
    [Playing] [Break] [Jump] [Snooker]                [Use all four]
    [House] [Blue stain] [Honey maple] [Harbour] ...  (strip, scrolls)

- A cue that is not owned shows how it is had in place of "Use this cue": the rival to beat, or "In the store soon".
- **Try on table** opens Practice with that very cue in hand for every shot, owned or not, in a game that fits the type; the
  picking up by itself waits until Practice is left. A break cue starts on a full rack, the others after the break.
- From the pause menu, trying a cue puts the match away to be continued, as Saved positions does. Where that is not possible
  (online, lessons, the lag) the button is off.
- Mouse, keyboard and controller all work, as on the career screen.

**Others' cues.** Two players on one PC share the same cues, as today. Each career rival has a style that suits them, and a boss has the one you win. Easy, Medium and Pro use
simple ones. Online, each player sees the other's cues; the choice is sent before every match, a
rematch too, and holds for that match. What is sent while aiming says which type is in hand, because the angle alone does not
tell a player's raise from an automatic lift. An unknown style shows as the house cue.

## Rules for the build
- Looks only. Nothing in `src/core/` changes how a shot plays, and the shot hashes stay the same.
- The room behind the cue ball is still worked out with the one cue length and thickness of `cue_room.hpp`. No drawn cue
  may be longer or, at any point, wider than today's drawn cue. So "thicker" means today's shaft, and the others are slimmer.
- A style's handle is **one picture wrapped round it**, plus which parts are metal. Drawn by code today; a painted picture
  can take its place later without other changes.
- Pictures are made only for the cues in use and the one on show, never during a shot, and smaller on Low.
  At most 50 MB of graphics memory for all cues on High, and no new files beside the exe.
- Styles are saved by a fixed word (`porcelain`), never by position in the list. The old `cue=` number is read and applied to
  all four types.
- "Does the player own this cue?" is asked in one place, per style and type. Today it answers from the career; the store
  will add to it.
- The online version goes from 2 to 3.
- English and Chinese for every label; both manuals; no real maker's name or a copy of a real design.

## Approaches
1. **Drawn by the game:** sharp, small, free, ours; clean shapes only.
2. **Painted pictures:** the richest look; costs an artist, and the download grows.
3. **Both (chosen by the owner):** the game draws all of today's styles, and the wrapped-picture rule above keeps the door open.

## Tests
- Try on table: the cue stays in hand over several shots, and afterwards the player's own come back.
- Which cue is picked up: break, second shot, raise just under and at the jump angle, automatic lift, lag, snooker.
- Every style has all four types, both names, a family and a way to get it; at least two thirds need no money.
- Prizes: each boss, all stars, and an old career that already won them.
- Old and damaged settings; a style no longer known.
- No drawn cue is longer or wider than allowed, at every point.
- Online: both sides see each other's four cues, also after a change before a rematch, and the same type in hand; a wrong value shows the house cue.
- Pictures of all fifteen styles and the screen in both languages, shown to the owner before any push.

## Left to the builder
How the patterns are coded, which rival has which style, the order of the strip, sizes of pictures, file names.
