# Table models

The Chinese, snooker and American tables as Blender models, built by script from the game's own sizes, one of each for each size of
its pockets. The game reads the results from `assets/table` (`src/app/renderer/table_model.*`); they are put into the program while it
is built. On Low the game draws its simpler tables (`table_mesh.cpp`) instead. `target_*.jpg` are the looks the owner liked (Blender's
slow pictures, not live ones).

    cd tools/table-model
    python3.13 -m venv venv && venv/bin/pip install bpy==5.3.1 pillow scipy shapely
    mkdir -p tex out
    venv/bin/python tex.py tex ../../assets/fonts/Rubik-Black.ttf    # materials, 30 s
    cp tex/game/*.png ../../assets/table/                            # the four the game uses
    for table in chinese snooker american; do for size in pro club standard; do       # about 8 minutes each
        venv/bin/python build.py "$PWD" $table $size                 # out/<table>_<size>.blend: the table only
        venv/bin/python export.py "$PWD" $table $size ../../assets/table/${table}_$size.bin
    done; done

Then build the game and run `ctest`: `tests/test_table_model.cpp` checks each model against the cushions and pockets the
balls really hit. No graphics card needed.

- `build.py` runs its parts as one script: `common.py` (helpers, bed, cushions), `leather.py`, the table's own file (`chinese.py`,
  `snooker.py`, `american.py`), `drop.py` (inside the pockets), `scene.py` (a hall, only for pictures) and `join.py`.
- `geo/*.json`: the tables' sizes, written by `geometry_dump.cpp`
  (`g++ -std=c++20 -I../../src geometry_dump.cpp <build>/libpool_core.a`, then `./a.out chinese 0 > geo/chinese_pro.json`; 1 club, 2 standard).
  **After a change of the table's sizes in `src/core`, write these again and rebuild the models**; until then the tests fail, and
  the game falls back to the simple table.
- `export.py` works out once, for every point, how open it is to the room, how much of the lamp it sees and how much lit cloth it
  sees. The strength and colour of the lamp and the colour of the cloth stay live. It keeps one quarter of the table, as the four
  are alike (the rods under the middle pockets run one way: half; there is only one long rest: whole), and leaves out the faces from which no line of sight gets out of the table.
- Drawn in quarters, so that those out of view can be left out. Triangles: Chinese and snooker 250,000 to 340,000, American 140,000.
- A picture made by Blender, with a hall, balls and a cue:
  `venv/bin/python build.py "$PWD" snooker`, then `venv/bin/python render.py "$PWD" snooker hero 800 32 "$PWD/out/hero.png"` (views are in `cams_*.json`).
