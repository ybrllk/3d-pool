# build.py <here> <chinese|snooker|american> [pro|club|standard]: builds a table as a Blender model, out/<table>_<size>.blend.
# Without a size: the table in a hall with balls and a cue, to make pictures of (render.py), out/<table>.blend.
# Its parts are one script in pieces that share their names: common (helpers, bed, cushions), the table's own, and the ends.
import sys
for part in ("common", "leather", sys.argv[2], "drop", "scene", "join"): exec(compile(open(f"{sys.argv[1]}/{part}.py").read(), part + ".py", "exec"))
