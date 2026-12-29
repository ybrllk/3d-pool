# Table model (trial)

The Chinese table as a Blender model, built by script from the game's own sizes. **Not in the game yet**: nothing here is
built, tested or shipped with it. `target.jpg` is the look the owner liked (Blender's slow picture, not a live one).

    cd tools/table-model
    python3.13 -m venv venv && venv/bin/pip install bpy==5.3.1 pillow scipy shapely
    mkdir -p tex out
    venv/bin/python tex.py tex ../../assets/fonts/Rubik-Black.ttf   # materials, 15 s
    venv/bin/python build.py "$PWD"                                 # out/table.blend and out/table.glb, 10 s
    venv/bin/python render.py "$PWD" hero 800 32 "$PWD/out/hero.png" # a picture; views are in cams.json

No graphics card needed. `geo.json` holds the table's sizes, written by `geometry_dump.cpp`
(`g++ -std=c++20 -I../../src geometry_dump.cpp <build>/libpool_core.a`).

About 327,000 triangles in 36 pieces, one per material, with the hall, the balls and the cue. The game needs only the table.

Next steps, proposed; the owner decides each one:

1. The table in our own engine, pictures only. Then stop.
2. Soft light and shadows worked out once in Blender and saved in the table. Balls, cue and their shadows stay live.
3. Finish: a simpler table for Low, aiming still smooth on a GTX 1650, tests, previews, then a version for testers.
4. The snooker and American tables.
