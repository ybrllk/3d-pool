# Table model

The Chinese table as a Blender model, built by script from the game's own sizes, one for each size of its pockets. The game
reads the results from `assets/table` (`src/app/renderer/table_model.*`); they are put into the program while it is built.
On Low the game draws its simpler table (`table_mesh.cpp`) instead. `target.jpg` is the look the owner liked (Blender's slow
picture, not a live one).

    cd tools/table-model
    python3.13 -m venv venv && venv/bin/pip install bpy==5.3.1 pillow scipy shapely
    mkdir -p tex out
    venv/bin/python tex.py tex ../../assets/fonts/Rubik-Black.ttf    # materials, 20 s
    cp tex/game/*.png ../../assets/table/                            # the three the game uses
    for size in pro club standard; do                                # about 8 minutes each
        venv/bin/python build.py "$PWD" $size                        # out/<size>.blend: the table only
        venv/bin/python export.py "$PWD" $size ../../assets/table/$size.bin
    done

Then build the game and run `ctest`: `tests/test_table_model.cpp` checks each model against the cushions and pockets the
balls really hit. No graphics card needed.

- `geo/*.json`: the table's sizes, written by `geometry_dump.cpp`
  (`g++ -std=c++20 -I../../src geometry_dump.cpp <build>/libpool_core.a`, then `./a.out 0 > geo/pro.json`, 1 club, 2 standard).
  **After a change of the table's sizes in `src/core`, write these again and rebuild the models**; until then the tests fail, and
  the game falls back to the simple table.
- `export.py` works out once, for every point, how open it is to the room, how much of the lamp it sees and how much lit cloth it
  sees. The strength and colour of the lamp and the colour of the cloth stay live. It keeps one quarter of the table, as the four
  are alike (the rods under the middle pockets run one way: half), and leaves out the faces from which no line of sight gets out of the table.
- About 260,000 triangles are drawn, in quarters so that those out of view can be left out; each file is about 0.5 MB.
- A picture made by Blender, with a hall, balls and a cue:
  `venv/bin/python build.py "$PWD"`, then `venv/bin/python render.py "$PWD" hero 800 32 "$PWD/out/hero.png"` (views are in `cams.json`).

Not done, the owner decides: the snooker and American tables in the same way.
