# The arena

The room of the ranked matches as a Blender model with its light saved in it, built by script. The game reads `assets/room/arena.bin`
(`src/app/renderer/room_model.*`, put into the program while it is built) and shows it as it was lit: nothing about it is worked out
while one plays. Everybody gets the same room, on Low too. What changes or shines stays in the game (`arena()` in
`src/app/renderer/club_scene.cpp`): the ring lamp over the table, the two screens with names and score, the name on the scorer's
desk, the faint beams, the blue shine on the floor and the lamps' reflections in it.

    cd tools/room-model
    mkdir -p out
    ../table-model/venv/bin/python build.py "$PWD"                                                       # out/arena.blend, 20 s
    ../table-model/venv/bin/python export.py "$PWD" ../table-model/out ../../assets/room/arena.bin 300   # the light, 6 minutes on 4 cores

`export.py` needs the three tables' `<table>_club.blend` from `tools/table-model`: each throws its own shadow on the carpet, so the
carpet is in the file three times and the game shows one. A last number of 24 instead of 300 gives a grainy draft in 2 minutes.

- `build.py`: hall, stage, stands, people, chairs, desk, cameras, cup. Matt colours only. Long pieces get points between their ends,
  as the light is kept in the points.
- `export.py`: leaves out what no camera can see (the camera's limits are `cameraRoom` in `src/app/rooms/room_looks.cpp`: keep the
  two alike), lights the rest, and packs it in pieces, so that those out of view can be left out.
- About 130,000 triangles; `tests/test_room_model.cpp` holds it under 150,000.
