# export.py <here> <tables> <out.bin> [samples]: lights out/arena.blend, saves the light in its points and packs what the game can see of it.
# tables: where tools/table-model keeps its <table>_club.blend. Read by src/app/renderer/room_model.cpp, which says what the file looks like.
import bpy, bmesh, math, os, struct, sys, time, zlib
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE + "/../table-model")
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from order import order
B, TABLES, OUT = sys.argv[1:4]; SPP = int(sys.argv[4]) if len(sys.argv) > 4 else 384
T0 = time.time(); say = lambda *a: print(f"{time.time() - T0:5.0f} s", *a, flush=True)
bpy.ops.wm.open_mainfile(filepath=B + "/out/arena.blend", load_ui=False, use_scripts=False); sc = bpy.context.scene
STAGE = .055; FLOOR = -.8 - STAGE; G = lambda x, y, z: Vector((x, -z, y))

# ---------------------------------------------------------------- what can be seen from where the camera can be
def join(objs, name):
    for o in objs:
        o.data = o.data.copy() if o.data.users > 1 else o.data
        for s in o.material_slots: # What an object says it is made of goes into its mesh
            if s.link == "OBJECT": m = s.material; s.link = "DATA"; s.material = m
    with bpy.context.temp_override(active_object=objs[0], selected_editable_objects=objs, selected_objects=objs, object=objs[0]):
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True); bpy.ops.object.join()
    objs[0].name = name; return objs[0]
rug = [o for o in sc.objects if o.name.startswith("Rug")][0]; hidden = [o for o in sc.objects if o.name.startswith("_")]
room = join([o for o in sc.objects if o is not rug and o not in hidden], "Room"); me = room.data
bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.triangulate(bm, faces=bm.faces[:]); bm.to_mesh(me); bm.free()
co = np.empty(len(me.vertices) * 3, "f"); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3).astype("f8")
tri = np.empty(len(me.polygons) * 3, "i"); me.polygons.foreach_get("vertices", tri); tri = tri.reshape(-1, 3)
solid = BVHTree.FromPolygons(co.tolist(), tri.tolist(), all_triangles=True); rng = np.random.default_rng(5); N = 400
eyes = np.stack([rng.uniform(-4.55, 4.55, N), rng.uniform(-7.05, 7.05, N), FLOOR + STAGE + .15 + 4.0 * rng.random(N) ** 1.5], 1) # RoomBounds of the arena
eyes[:16] = [(x, z, FLOOR + y) for x in (-4.55, 4.55) for z in (-7.05, 7.05) for y in (.25, 1.2, 2.4, 4.2)]; eye = [Vector(e) for e in eyes]
a, b, c = co[tri[:, 0]], co[tri[:, 1]], co[tri[:, 2]]; n = np.cross(b - a, c - a); big = np.linalg.norm(n, axis=1); n /= np.maximum(big, 1e-12)[:, None]; mid = (a + b + c) / 3
show = np.zeros(len(tri), bool)
KEPT = B + "/out/seen.npz"; old = np.load(KEPT) if os.path.exists(KEPT) else None # Only worked out again for another model
same = old is not None and old["co"].shape == co.shape and np.array_equal(old["co"], co)
if same: show = old["show"]
for i in [] if same else np.flatnonzero(big > 1e-9):
    to = eyes - mid[i]; d = np.linalg.norm(to, axis=1); face = (to @ n[i]) / d; can = np.flatnonzero(face > .02)
    if len(can) == 0: continue
    can = can[np.argsort(-face[can] / (1 + .1 * d[can]))][::max(1, len(can) // 60)]; up = Vector(n[i]) * 1e-3
    for p in (mid[i], a[i] * .9 + mid[i] * .1, b[i] * .9 + mid[i] * .1, c[i] * .9 + mid[i] * .1):
        p = Vector(p) + up
        for e in can:
            r = eye[e] - p; l = r.length
            if solid.ray_cast(p, r / l, l)[0] is None: show[i] = True; break
        if show[i]: break
np.savez_compressed(KEPT, co=co, show=show); say("seen", show.sum(), "of", len(tri))
def without(o, drop, name):
    k = o.copy(); k.data = o.data.copy(); k.name = name; sc.collection.objects.link(k); bm = bmesh.new(); bm.from_mesh(k.data); bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.faces[i] for i in np.flatnonzero(drop)], context="FACES"); bm.to_mesh(k.data); bm.free(); return k
back = without(room, show, "Back"); seen = without(room, ~show, "Seen"); bpy.data.objects.remove(room)

# ---------------------------------------------------------------- the tables, each as high as the stage
tables = {}
for t, floor in (("chinese", -.80), ("snooker", -.86), ("american", -.775)):
    with bpy.data.libraries.load(f"{TABLES}/{t}_club.blend") as (src, dst): dst.objects = src.objects
    tables[t] = [o for o in dst.objects if o and o.type == "MESH"]
    for o in tables[t]: sc.collection.objects.link(o); o.location.z += -.8 - floor; o.hide_render = True

# ---------------------------------------------------------------- the light
def aim(l, p, at):
    o = bpy.data.objects.new("L", l); sc.collection.objects.link(o); o.location = G(*p); o.rotation_euler = (G(*at) - G(*p)).to_track_quat("-Z", "Y").to_euler(); return o
def area(p, at, sx, sy, pw, col):
    l = bpy.data.lights.new("L", "AREA"); l.shape = "RECTANGLE"; l.size = sx; l.size_y = sy; l.energy = pw; l.color = col; return aim(l, p, at)
def spot(p, at, pw, col, deg, soft=.5):
    l = bpy.data.lights.new("L", "SPOT"); l.energy = pw; l.color = col; l.spot_size = math.radians(deg); l.spot_blend = soft; l.shadow_soft_size = .08; return aim(l, p, at)
CY, hx, hz = 1.05, .55, 1.25; white = (1, .965, .91); cool = (.93, .96, 1); warm = (1, .90, .78)
# The people stay in the dark: what lights the hall is not for them, but they are one mesh with it. So they are taken out of it here
def part(o, names, name):
    take = np.array([o.material_slots[p.material_index].material.name[2:] in names for p in o.data.polygons]); k = without(o, ~take, name); rest = without(o, take, o.name + "Hall"); bpy.data.objects.remove(o); return rest, k
FOLK = {"folk0", "folk1", "folk2", "folk3", "folk4", "locks", "locks2", "face", "seat", "top", "legs", "skin", "hair", "shoe"}
seen, folk = part(seen, FOLK, "SeenFolk"); back, folk2 = part(back, FOLK, "BackFolk")
seen, wall = part(seen, {"panel"}, "SeenPanel")
hall = bpy.data.collections.new("Hall"); [hall.objects.link(o) for o in (seen, back, rug, wall)]
def hallonly(o): o.light_linking.receiver_collection = hall
for s in (-1, 1): area((s * (hx - .1), CY - .01, 0), (s * (hx - .1), -1, 0), .19, 2 * hz, 46, white); area((0, CY - .01, s * (hz - .1)), (0, -1, s * (hz - .1)), 2 * hx - .4, .19, 16, white)
area((0, 2.4, -6.3), (0, .45, -7.85), 1.2, .5, 9, (1, .88, .70))
for s in (-1, 1):
    for z in (-5.0, 0, 5.0): area((s * 7.25, 3.75, z), (s * 5.0, 1.0, z), 4.2, .30, 560, cool) # behind the people: an edge of light on heads and shoulders
    for z in (-6, -3, 0, 3, 6): area((s * 6.60, 1.95, z), (s * 7.5, 2.9, z), 2.9, .10, 4.5, warm) # the faint glow on the wall they stand out against
    hallonly(area((s * 3.4, 3.3, 0), (s * 3.9, -.8, 0), 1.2, 15, 80, (1, .97, .93))) # over the walkways
    for x in (-5.6, -3.4, 3.4, 5.6): area((x, -.60, s * 8.25), (x, 1.2, s * 8.85), 1.2, .10, 20, warm) # up the drapes
    spot((s * 1.3, 2.5, -4.9), (0, .25, -7.85), 170, (1, .86, .64), 18, .6) # the cup
    hallonly(spot((-3.1, 2.95, s * 2.6), (-3.95, -.4, s * 1.35), 360, (1, .95, .88), 44, .8)); hallonly(spot((3.1, 2.95, s * 1.9), (3.95, -.2, s * .6), 150, (1, .96, .9), 44, .8))

import addon_utils; addon_utils.enable("cycles", default_set=True)
sc.render.engine = "CYCLES"; cy = sc.cycles; cy.device = "CPU"; cy.samples = SPP; cy.use_adaptive_sampling = False; cy.use_denoising = False; cy.max_bounces = cy.diffuse_bounces = 4; cy.sample_clamp_indirect = 4; cy.caustics_reflective = cy.caustics_refractive = False
sc.world = bpy.data.worlds.new("dark"); sc.world.use_nodes = True; sc.world.node_tree.nodes["Background"].inputs[1].default_value = 0
bk = sc.render.bake; bk.use_pass_glossy = bk.use_pass_transmission = False; bk.use_pass_direct = bk.use_pass_indirect = bk.use_pass_diffuse = bk.use_pass_emit = True
def bake(o):
    m = o.data; at = m.color_attributes.get("bake") or m.color_attributes.new("bake", "FLOAT_COLOR", "CORNER"); m.color_attributes.active_color = at
    bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active = o; bpy.ops.object.bake(type="COMBINED", target="VERTEX_COLORS")
    c = np.empty(len(m.loops) * 4, "f"); at.data.foreach_get("color", c); c = c.reshape(-1, 4)[:, :3].astype("f8")
    vi = np.empty(len(m.loops), "i"); m.loops.foreach_get("vertex_index", vi); no = np.empty(len(m.loops) * 3, "f"); m.corner_normals.foreach_get("vector", no); mi = np.repeat([p.material_index for p in m.polygons], 3)
    v = np.empty(len(m.vertices) * 3, "f"); m.vertices.foreach_get("co", v); v = v.reshape(-1, 3).astype("f8")
    key = np.concatenate([np.round(v[vi] * 5000).astype("i"), np.round(no.reshape(-1, 3) * 4).astype("i"), mi[:, None]], 1); _, k = np.unique(key, axis=0, return_inverse=True); k = k.ravel()
    c = np.stack([(np.bincount(k, c[:, i]) / np.bincount(k))[k] for i in range(3)], 1) # Corners that share a place and a direction share their light
    names = np.array([s.material.name[2:] for s in o.material_slots]); return v[vi].reshape(-1, 3, 3), c.reshape(-1, 3, 3), names[mi[::3]]
def stand(t):
    for k, v in tables.items():
        for o in v: o.hide_render = k != t
stand("chinese"); got = []
for o in (seen, folk, wall): got.append(bake(o)); say("lit", o.name, len(got[-1][0]))
rugs = {}
for t in tables: stand(t); rugs[t] = bake(rug); say("lit the carpet under", t)

# ---------------------------------------------------------------- the file
P = np.concatenate([g[0] for g in got]); C = np.concatenate([g[1] for g in got]); K = np.concatenate([g[2] for g in got]); mid = P.mean(1)
GLOW = {"blueline", "dimline", "lens", "red", "monitor", "warmline"}; STILL, GROUND, SHINES, CARPETS = 0, 1, 2, 3 # RoomPiece
y = mid[:, 2] - FLOOR; where = np.select([y > 3.62, mid[:, 0] < -4.62, mid[:, 0] > 4.62, mid[:, 1] > 7.1, mid[:, 1] < -7.1], [0, 1, 2, 3, 4], 5) # So that what is out of view can be left out
glow = np.isin(K, list(GLOW)); ground = K == "floor"; parts = [(STILL, P[k], C[k]) for w in range(6) if (k := (where == w) & ~glow & ~ground).any()]
parts += [(GROUND, P[ground], C[ground]), (SHINES, P[glow], C[glow])] + [(CARPETS + i, rugs[t][0], rugs[t][1]) for i, t in enumerate(("chinese", "snooker", "american"))]
REACH = 9.5; blob = []; total = 0
for kind, p, c in parts:
    p = p.reshape(-1, 3); c = np.maximum(c.reshape(-1, 3), 0); top = float(c.max() if kind == SHINES else min(np.percentile(c, 99.95) * 1.1, c.max()))
    q = np.concatenate([np.round(np.stack([p[:, 0], p[:, 2] - FLOOR - STAGE, -p[:, 1]], 1) / REACH * 32767), np.round(np.clip(c / top, 0, 1) ** (1 / 2.2) * 255) - 128], 1).astype("i4")
    u, inv = np.unique(q, axis=0, return_inverse=True); t = inv.ravel().reshape(-1, 3); t = order(t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])], len(u))
    used, first = np.unique(t, return_index=True); used = used[np.argsort(first)]; rank = np.zeros(len(u), "i8"); rank[used] = np.arange(len(used)); u = u[used]; idx = rank[t].ravel(); assert len(u) < 65536; total += len(t)
    blob.append(struct.pack("<BBHIfI", kind, 0, 0, len(u), top, len(idx)))
    for i in range(3): d = np.diff(u[:, i], prepend=0).astype("<i2").tobytes(); blob += [d[0::2], d[1::2]] # Each column as the step from the last value: that packs far better
    for i in range(3, 6): blob.append(np.diff(u[:, i], prepend=0).astype("i1").tobytes())
    d = np.diff(idx, prepend=0).astype("<i2").tobytes(); blob += [d[0::2], d[1::2]]; say("part", kind, len(t), "triangles", len(u), "points, brightest %.3f" % top)
raw = struct.pack("<I", len(parts)) + b"".join(blob); z = zlib.compressobj(9, zlib.DEFLATED, -15); packed = z.compress(raw) + z.flush()
open(OUT, "wb").write(struct.pack("<4sIf", b"BRM1", len(raw), REACH) + packed); say("TOTAL", total, "triangles", len(raw), "->", len(packed), "bytes")
