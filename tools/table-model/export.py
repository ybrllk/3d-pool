# export.py <here> <chinese|snooker|american> <pro|club|standard> <out.bin>: the light on the table worked out once, and one quarter of it packed for the game.
# Read by src/app/renderer/table_model.cpp, which says what the file looks like. Game axes: x, y up, z.
import bpy, bmesh, json, os, struct, sys, zlib
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from order import order
B, TABLE, SIZE, OUT = sys.argv[1:5]
SAMPLES = 128
g = json.load(open(f"{B}/geo/{TABLE}_{SIZE}.json"))
bpy.ops.wm.open_mainfile(filepath=f"{B}/out/{TABLE}_{SIZE}.blend", load_ui=False, use_scripts=False)
s = bpy.context.scene
s.render.engine = "CYCLES"; s.cycles.device = "CPU"; s.cycles.samples = SAMPLES; s.cycles.use_denoising = False
s.world = bpy.data.worlds.new("dark"); s.world.use_nodes = True
s.world.node_tree.nodes["Background"].inputs[1].default_value = 0
s.world.light_settings.distance = 0.35
objs = {o.name: o for o in s.objects if o.type == "MESH"}
ORDER = {"chinese": ["RailWood", "Leather", "Silver", "Gold", "Gold_middle", "GoldSatin", "Panel", "BlackLacquer", "PocketLining", "PocketLining_middle", "Thread", "Pearl", "Underside", "Cloth"],
         "snooker": ["Mahogany", "TanLeather", "TanLeather_middle", "GoldPaint", "DarkMould", "Iron", "Iron_middle", "Brass", "Brass_middle", "Maple_alone", "Iron_alone", "Brass_alone", "PocketLining", "Thread", "Underside", "Cloth"],
         "american": ["Charcoal", "Aluminium", "Rubber", "BlackSatin", "PocketLining", "Pearl", "Underside", "Cloth"]}[TABLE]
KIND = {n: i for i, n in enumerate(["Cloth", "RailWood", "Leather", "Silver", "Gold", "GoldSatin", "Panel", "BlackLacquer", "PocketLining", "Thread", "Pearl", "Underside",
    "Mahogany", "TanLeather", "GoldPaint", "DarkMould", "Iron", "Brass", "Charcoal", "Aluminium", "Rubber", "BlackSatin", "Maple"])} # TablePiece
assert set(objs) == set(ORDER), set(objs) ^ set(ORDER)

# The floor under the legs darkens their feet
me = bpy.data.meshes.new("floor"); f = g["floor"]; me.from_pydata([(-6, -6, f), (6, -6, f), (6, 6, f), (-6, 6, f)], [], [(0, 1, 2, 3)])
floor = bpy.data.objects.new("floor", me); s.collection.objects.link(floor)

white = bpy.data.materials.new("white"); white.use_nodes = True
p = white.node_tree.nodes["Principled BSDF"]; p.inputs["Base Color"].default_value = (1, 1, 1, 1); p.inputs["Roughness"].default_value = 1; p.inputs["Specular IOR Level"].default_value = 0
glow = white.copy(); glow.node_tree.nodes["Principled BSDF"].inputs["Emission Color"].default_value = (1, 1, 1, 1)
glow.node_tree.nodes["Principled BSDF"].inputs["Emission Strength"].default_value = 1

STEP = {"RailWood": .13, "Silver": .16, "Gold": .30, "Panel": .028, "BlackLacquer": .14, "Mahogany": .13, "GoldPaint": .14, "DarkMould": .14, "Charcoal": .13, "Aluminium": .14, "BlackSatin": .12}
for n, o in objs.items():
    o.data.materials.clear(); o.data.materials.append(white)
    if n in ("Mahogany", "Charcoal"): # The top of a rail: cut into squares, or the light of one point runs a long way. No cut lies under a diamond
        bm = bmesh.new(); bm.from_mesh(o.data); W, L = g["w"], g["l"]
        cuts = [(0, (i + .5) * W / 16) for i in range(-9, 9)] + [(1, (i + .5) * L / 32) for i in range(-17, 17)] + [(a, s * (e / 2 + d)) for a, e in ((0, W), (1, L)) for s in (-1, 1) for d in (.078, .128)]
        for a, at_ in cuts: bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=[at_ * (a == 0), at_ * (a == 1), 0], plane_no=[a == 0, a == 1, 0])
        bm.to_mesh(o.data); bm.free()
    if n in STEP: # Long pieces need points between their ends to hold the light
        bm = bmesh.new(); bm.from_mesh(o.data)
        while e := [x for x in bm.edges if x.calc_length() > STEP[n]]: bmesh.ops.subdivide_edges(bm, edges=e, cuts=1)
        bmesh.ops.triangulate(bm, faces=[x for x in bm.faces if len(x.verts) > 3]); bm.to_mesh(o.data); bm.free()
    o.data.calc_loop_triangles()

def bake(o, kind):
    "one number for every point of the mesh"
    me = o.data; a = me.color_attributes.get("bake") or me.color_attributes.new("bake", "FLOAT_COLOR", "CORNER"); me.color_attributes.active_color = a
    bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active = o
    if kind == "AO": bpy.ops.object.bake(type="AO", target="VERTEX_COLORS")
    else: bpy.ops.object.bake(type="DIFFUSE", pass_filter={"DIRECT"}, target="VERTEX_COLORS")
    c = np.empty(len(me.loops) * 4, "f"); a.data.foreach_get("color", c); return c.reshape(-1, 4)[:, 0].astype("f8")

def smooth(o, v):
    "corners that share a place and a direction share a value"
    me = o.data; vi = np.empty(len(me.loops), "i"); me.loops.foreach_get("vertex_index", vi)
    no = np.empty(len(me.loops) * 3, "f"); me.corner_normals.foreach_get("vector", no)
    key = np.concatenate([vi[:, None], np.round(no.reshape(-1, 3) * 8).astype("i")], 1); _, k = np.unique(key, axis=0, return_inverse=True); k = k.ravel()
    return (np.bincount(k, v) / np.bincount(k))[k]

def places(o):
    me = o.data; co = np.empty(len(me.vertices) * 3, "f"); me.vertices.foreach_get("co", co)
    vi = np.empty(len(me.loops), "i"); me.loops.foreach_get("vertex_index", vi); no = np.empty(len(me.loops) * 3, "f"); me.corner_normals.foreach_get("vector", no)
    return co.reshape(-1, 3)[vi].astype("f8"), no.reshape(-1, 3).astype("f8")

LAMP = (0.55, 1.25, g["top"] + 1.0) # SceneLighting::canopyHalf and where the scene hangs it
def unblocked(P, N):
    "light from the whole lamp if nothing stood in the way"
    e = np.zeros(len(P)); X = (np.arange(8) + .5) / 4 - 1; Y = (np.arange(16) + .5) / 8 - 1
    for x in X:
        for y in Y:
            d = np.array([x * LAMP[0], y * LAMP[1], LAMP[2]]) - P; r2 = (d * d).sum(1); r = np.sqrt(r2)
            e += np.maximum((d * N).sum(1) / r, 0) * np.maximum(d[:, 2] / r, 0) / r2
    return e / (8 * 16) * 4 * LAMP[0] * LAMP[1] / np.pi

open_ = {n: smooth(o, bake(o, "AO")) for n, o in objs.items()}
light = bpy.data.lights.new("lamp", "AREA"); light.shape = "RECTANGLE"; light.size = 2 * LAMP[0]; light.size_y = 2 * LAMP[1]; light.energy = 100
lamp = bpy.data.objects.new("lamp", light); lamp.location = (0, 0, LAMP[2]); s.collection.objects.link(lamp)
lit = {}
for n, o in objs.items():
    lit[n] = bake(o, "LIGHT")
TOP = {"chinese": "Pearl", "snooker": "Mahogany", "american": "Pearl"}[TABLE] # Lies on top, in the full light
P, N = places(objs[TOP]); full = unblocked(P, N); top = N[:, 2] > .99
k = np.median(lit[TOP][top] / full[top]); print("lamp scale", k)
for n in lit:
    P, N = places(objs[n]); full = unblocked(P, N) * k; seen = full > .03 * k
    lit[n] = smooth(objs[n], np.where(seen, np.clip(lit[n] / np.maximum(full, 1e-9), 0, 1), open_[n]))
light.energy = 0; o = objs["Cloth"]; o.data.materials.append(glow)
for f in o.data.polygons: f.material_index = 1 if f.center.z > -.002 and f.normal.z > .5 else 0 # What the lamp shines on
cloth = {n: smooth(o, bake(o, "LIGHT")) for n, o in objs.items()}

if TABLE == "chinese":
    # The panels lie close behind their mouldings, and single points of them came out black: they get one soft curve from top to bottom,
    # from the better lit points at each height
    P, _ = places(objs["Panel"]); mm = P[:, 2] * 1000; at = np.arange(np.floor(mm.min()), np.ceil(mm.max()) + 1)
    for a in (open_, lit, cloth):
        v = a["Panel"]; near = lambda h, r: np.abs(at - h) <= r
        best = np.array([np.percentile(v[k], 80) if (k := np.abs(mm - h) <= 2).any() else 0 for h in at])
        best = np.array([best[near(h, 8)].max() for h in at]); a["Panel"] = np.interp(mm, at, [best[near(h, 8)].mean() for h in at])

def clip(T, axis):
    "keep the half where axis >= 0; new corners on the cut are exact"
    d = T[:, :, axis]; keep = (d >= -1e-7).all(1); mix = ~keep & (d > 1e-7).any(1); out = [T[keep]]
    for t in T[mix]:
        poly = []
        for i in range(3):
            a, b = t[i], t[(i + 1) % 3]
            if a[axis] >= 0: poly.append(a)
            if (a[axis] > 0) != (b[axis] > 0) and a[axis] != b[axis]:
                c = a + (b - a) * (a[axis] / (a[axis] - b[axis])); c[axis] = 0; poly.append(c)
        for i in range(1, len(poly) - 1): out.append(np.array([[poly[0], poly[i], poly[i + 1]]]))
    return np.concatenate(out)

def oct_(n):
    n = n / np.abs(n).sum(1, keepdims=True); x, y, z = n.T; sx, sz = np.where(x >= 0, 1, -1), np.where(z >= 0, 1, -1); low = y < 0
    return np.stack([np.where(low, (1 - np.abs(z)) * sx, x), np.where(low, (1 - np.abs(x)) * sz, z)], 1)

# Everything but the floor, to look out from inside it
co = []; fa = []; at = 0
for o in objs.values():
    v = np.empty(len(o.data.vertices) * 3, "f"); o.data.vertices.foreach_get("co", v); t = np.empty(len(o.data.loop_triangles) * 3, "i"); o.data.loop_triangles.foreach_get("vertices", t)
    co.append(v.reshape(-1, 3)); fa.append(t.reshape(-1, 3) + at); at += len(o.data.vertices)
solid = BVHTree.FromPolygons(np.concatenate(co).tolist(), np.concatenate(fa).tolist(), all_triangles=True)
i = np.arange(400); up = (i + .5) / 400; way = np.stack([np.sqrt(1 - up * up) * np.cos(i * 2.39996), np.sqrt(1 - up * up) * np.sin(i * 2.39996), up], 1)
def out(p, d):
    "whether a look from there gets out. A face met from its front does not count: who looks in this way sees its back, which is not drawn"
    p = Vector(p); d = Vector(d)
    for _ in range(60):
        hit, n, _, _ = solid.ray_cast(p, d)
        if hit is None: return True
        if n.dot(d) > 0: return False
        p = hit + d * 2e-5
    return False
SPOTS = np.array([(1, 1, 1), (10, 1, 1), (1, 10, 1), (1, 1, 10), (6, 6, 1), (6, 1, 6), (1, 6, 6)], "f8"); SPOTS /= SPOTS.sum(1, keepdims=True)
def seen(T):
    "which triangles can be seen from outside the table: from the others, no look in 400 directions gets out"
    keep = np.ones(len(T), bool); long_ = np.max([np.linalg.norm(T[:, i, :3] - T[:, (i + 1) % 3, :3], axis=1) for i in range(3)], 0)
    for i in np.flatnonzero((T[:, :, 8] < .06).all(1) & (long_ < .03)): # The rest is open enough to be seen for certain
        a, b, c = ((p[0], -p[2], p[1]) for p in T[i, :, :3].tolist()); n = np.cross(np.subtract(b, a), np.subtract(c, a)); n /= np.linalg.norm(n)
        x = np.cross(n, (1, 0, 0) if abs(n[0]) < .7 else (0, 1, 0)); x /= np.linalg.norm(x); d = (way @ np.array([x, np.cross(n, x), n])).tolist()
        spots = (SPOTS @ np.array([a, b, c]) + n * 2e-5).tolist() # Its middle may be inside another piece while an edge shows
        keep[i] = any(out(p, k) for p in spots for k in d)
    return keep

REACH = float(np.ceil(max(np.abs(c).max() for c in co) * 10 + .01) / 10); print("reach", REACH) # The furthest a number of the file can say
blob = []; total = 0
for n in ORDER:
    o = objs[n]; me = o.data; P, N = places(o); uv = np.zeros(len(me.loops) * 2, "f"); me.uv_layers.active.uv.foreach_get("vector", uv); uv = uv.reshape(-1, 2)
    if n == "Cloth": flat = (np.abs(P[:, 2]) < .0005) & (N[:, 2] > .8); N[flat] = (0, 0, 1)
    L = lit[n]; C = cloth[n]
    V = np.concatenate([P[:, [0]], P[:, [2]], -P[:, [1]], N[:, [0]], N[:, [2]], -N[:, [1]], uv[:, [0]], 1 - uv[:, [1]], open_[n][:, None], L[:, None], C[:, None]], 1)
    t = np.empty(len(me.loop_triangles) * 3, "i"); me.loop_triangles.foreach_get("loops", t); T = V[t].reshape(-1, 3, V.shape[1])
    whole = len(T)
    across = [] if n.endswith("_alone") else [0] if n.endswith("_middle") else [0, 2] # Alike on both sides
    for ax in across: T = clip(T, ax)
    area = np.linalg.norm(np.cross(T[:, 1, :3] - T[:, 0, :3], T[:, 2, :3] - T[:, 0, :3]), axis=1); T = T[area > 1e-10]
    T = T[seen(T)]
    v = T.reshape(-1, 11)
    nn = v[:, 3:6]
    for ax in across:
        on = np.abs(v[:, ax]) < 1e-6; side = on & (np.abs(nn[:, ax]) < .9); nn[side, ax] = 0 # The two halves meet without a seam
    nn /= np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-9)
    lo = v[:, 6:8].min(0); span = max(1e-6, float((v[:, 6:8] - lo).max()))
    q = np.concatenate([np.round(v[:, :3] / REACH * 32767), np.round(oct_(nn) * 32767), np.round((v[:, 6:8] - lo) / span * 65535) - 32768, np.round(np.clip(v[:, 8:11], 0, 1) * 255) - 128], 1).astype("i4")
    u, first, inv = np.unique(q, axis=0, return_index=True, return_inverse=True); inv = inv.ravel()
    tri = inv.reshape(-1, 3); tri = order(tri[(tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 0] != tri[:, 2])], len(u))
    used, first = np.unique(tri, return_index=True); used = used[np.argsort(first)]; rank = np.zeros(len(u), "i8"); rank[used] = np.arange(len(used)); u = u[used]; idx = rank[tri].ravel()
    assert len(u) < 65536
    full = len(tri) * 2 ** len(across); total += full
    blob.append(struct.pack("<BBHIfff", KIND[n.split("_")[0]], sum(a // 2 + 1 for a in across), 0, len(u), *map(float, lo), span) + struct.pack("<I", len(idx)))
    # Columns, each as the step from the last value: that packs far better
    for c in range(7): d = np.diff(u[:, c], prepend=0).astype("<i2"); b = d.tobytes(); blob += [b[0::2], b[1::2]]
    for c in range(7, 10): blob.append(np.diff(u[:, c], prepend=0).astype("i1").tobytes())
    d = np.diff(idx, prepend=0).astype("<i2"); b = d.tobytes(); blob += [b[0::2], b[1::2]]
    print(f"{n:20s} {whole:7d} -> {full:7d} shown, {len(u):6d} points kept, open {v[:,8].mean():.2f} lamp {v[:,9].mean():.2f} cloth {v[:,10].mean():.2f}")
raw = struct.pack("<I", len(ORDER)) + b"".join(blob)
z = zlib.compressobj(9, zlib.DEFLATED, -15); packed = z.compress(raw) + z.flush()
open(OUT, "wb").write(struct.pack("<4sIfff", b"BTM2", len(raw), g["corner"], g["middle"], REACH) + packed); print("TOTAL", total, "triangles", len(raw), "->", len(packed), "bytes")
