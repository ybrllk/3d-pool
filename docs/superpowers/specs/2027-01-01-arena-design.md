# The arena as a TV final

The owner chose each point on 2027-01-01, saw a Blender picture beside the arena of that day, and said "Do it".

**Why:** a ranked match should feel like a real final. Today's arena is a loud blue show, and a blue table sinks into it.

**What the player sees**
- A dark, calm hall in charcoal and black with soft white light. The table is the brightest thing. One thin blue line round the stage.
- The crowd: dark shapes of seated people, not moving, a faint light behind them. Darker and with better hair and clothes than in the picture.
- At both ends a dim, still screen: both names, the score as it stands, and how long the match is. Without a match: the game's name.
- Nobody beside the table: two leather chairs, each with a table, water, towel and cue stand; the scorer's desk with the game's name; four cameras; the cup.
- The carpet darker than in the picture, with a weave. The wall behind the crowd dimmer.
- The table, balls and cloth keep their look.

**Not:** coloured ribbon, colour bars, giant 8, moving crowd, people beside the table.

**Approaches**
1. *Light saved in the points of the model* (chosen): Blender works out the light once; the game only shows it. Cheaper to draw than
   today's arena, which works out every lamp for every dot. Nothing in the room can change its light, and nothing needs to.
2. Light saved in pictures laid over the model: finer shadows, but several megabytes more to download.
3. Live light, as today: nothing to save, but it cannot look like the picture at a speed the owner's laptop can keep.

**How**
- `tools/room-model/` builds and lights the room by script, `assets/room/arena.bin` is the result, put into the program like the tables.
- At most 150,000 triangles. The carpet comes three times, once with the shadow of each table.
- The ring lamp stays in code: it follows the table's height and is hidden in views from above. The floor mirrors the screen and the lamps in a simple way.
- Low shows the same room if it is measured to be no slower than today's simple one; otherwise it leaves parts out.
- The screens are painted when a name or the score changes, never while balls roll unless it did.

**Done when:** tests for the file and for what the screen says; the whole play-through passes; no slower than before; the owner has
seen pictures from the game. Then ask before pushing.
