# Polish round: opening, transitions, ranks, cards, cues, room looks

**Asked for (owner, 2026-12-24, before going to sleep):** pictures of graphics directions; animation and transitions
throughout; more complex cues after trending real ones; card designs in the spirit of the animated, rank-coloured banners
of a well-known shooter; rank icons with an aura; an opening in which "the white ball [breaks] into balls once player
press any keys to enter the game with sound cue, then transition animation follows the mode ure playing (stick to ball
theme)"; and a check of the code and the game for bugs and exploits. "Just keep working." No questions were asked, so
every choice below is mine to defend and theirs to change. Nothing is pushed before they have seen the pictures.

Spirit, not copy: no emblem, frame, name or layout of another game, and no lookalike of a maker's cue.

## 1. Opening
- At start the game shows its own table, low behind the white, the rack beyond, the name in the title lettering and
  "Press any key". Any key, click or button strikes the white: a real break by the game's own physics with its own sounds,
  slowed down as the rack opens. The letters of the name scatter with the balls. Then the 8 comes at the player and the
  home screen opens behind it.
- About two seconds. A second press ends it at once. Keys that belong to the window (F11, Alt+Enter, Shift, Print Screen)
  do not start it. It never holds a message back: what was said about a damaged file is shown on the home screen.
- No opening with --nomenu, in pictures or in checks unless they ask for it.

## 2. Transitions
- The game never waits for one. The new screen is there at once; the picture of the old one lies on top and is taken away.
- Into a match: a big ball rolls across and takes the old picture with it: the 8 for Chinese 8-Ball, the 9 for American
  9-Ball, the 9 with a gold band for Chinese 9-Ball, the red with the colours behind it for snooker. 0.9 s. The table
  waits for it and so does the entrance; a press ends it and does nothing else.
- Between menus: the new screen opens as a circle from where the player clicked, with a rim in the ball colour of that
  screen; going back, the old one closes into one. 0.3 s.
- Panels (pause, results, questions) rise and settle in 0.18 s. Figures on the results count up.
- One switch in the settings, "Screen animations". Off: everything changes at once, the opening too.

## 3. Ranks
- A new opponent beside Easy, Medium and Pro: **Ranked**. The computer is as good as the rank says, best of 3 (snooker one
  frame, Chinese 9-Ball first to 20), the club pockets, no restart. It works in every game with one rank for all.
- Eight tiers, each a ball: Chalk, Bronze, Silver, Gold, Jade, Diamond, Master, Black Eight. The first seven have
  divisions III, II, I of 100 points. A win gives 30, 5 more for each win in a row up to 45; a loss takes 0 in Chalk, 10 in
  Bronze and Silver, 15 in Gold and Jade, 20 above. A tier once reached is never lost.
- **Against cheating oneself:** a ranked match has a saved place of its own. Left, it waits, and Ranked goes on with it
  before another can start, whatever game is chosen; other matches can be played meanwhile. No restart of a rack, no
  saved positions (a shot could be rehearsed), giving up is a loss, and a match is booked once.
- It waits from the moment it is known who breaks, not from the first shot, and the same rival and the same toss come
  back until it is played: nobody can look for an easier one. A won rack pays Chalk by how strong the tier plays: Chalk
  and Bronze as Easy, Silver to Jade as Medium, Diamond and above as Pro.
- The icon: a ball in the tier's material inside a setting that grows with the tier (ring, wings, laurel, crown), its
  division as pips, and an aura that breathes and throws sparks from Gold up.
- Shown: on the home screen while Ranked is chosen, on the card, at the entrance (the rival's too), after the match on a
  screen of its own where the points count and a new tier flashes in, and to a friend online.

## 4. Cards
- Backgrounds and frames may move: drifting light, sparks, petals, snow, stars. The motion is drawn over the painting, so
  the painting is still made once.
- "Rank banner" (background) and "Rank" (frame), free for all, take the colours and the ornament of the tier.
- New painted ones to buy or win, each with its own motion.
- The motion obeys the switch above.

## 5. Cues
- Eight new styles after what is popular now: no-wrap handles, asymmetric inlay, resin rivers in burl wood, forged steel,
  gold-mended cracks, star fields, koi and phoenix painting. Drawn from the material and the craft, never from a product.

## 6. Room looks
- Three directions as real pictures from the game, with the table, the light, the cloth and the balls up close. They stay
  behind a command-line word until the owner picks one.
- **Chosen on 2026-12-25:** the player picks. The owner set the arena for ranked matches and the club for online ones, and left the
  rest to me: club for matches on one PC and the stories, loft for practice, studio for training, and in the career club, loft, arena,
  arena. A pick counts for the kind of match being played, or for all with one button. The opening and the store's cloths keep the
  plain room, so that their words can be read. The pictures are painted while the player is in the menus.

## 7. Check of the game
- The window is never smaller than 1024 x 576, or panels do not fit.
- A question that takes the place of another has its own first button marked, so a controller can answer it.
- Saved files (edited, cut, swapped), Chalk farming, online trust, long play, and the shape of the code. What is wrong is
  fixed with a test first; what is a choice is reported.
