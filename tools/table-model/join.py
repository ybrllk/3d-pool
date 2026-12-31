# ---------------------------------------------------------------- join by material: few pieces for the game engine
by={}
for o in list(sc.objects):
    if o.type=="MESH": by.setdefault(o.data.materials[0].name+("_middle" if "one_way" in o else "_alone" if "alone" in o else ""),[]).append(o)
tri=0
for n,l in by.items():
    with bpy.context.temp_override(active_object=l[0],selected_editable_objects=l,selected_objects=l,object=l[0]): bpy.ops.object.join()
    import bmesh
    bm=bmesh.new(); bm.from_mesh(l[0].data); bmesh.ops.dissolve_degenerate(bm,edges=bm.edges,dist=1e-6); bm.to_mesh(l[0].data); bm.free()
    k=l[0].modifiers.new("t","TRIANGULATE"); k.keep_custom_normals=True; apply(l[0])
    l[0].name=n; l[0].data.name=n; l[0].data.calc_loop_triangles(); tri+=len(l[0].data.loop_triangles)
print({n:len(l[0].data.loop_triangles) for n,l in by.items()}); print("TRIANGLES",tri,"PIECES",len(by))
bpy.ops.wm.save_as_mainfile(filepath=B+("/out/%s_%s.blend"%(KIND,SIZE) if GAME else "/out/%s.blend"%KIND))
if GAME: sys.exit()
for o in sc.objects: o.select_set(True)
bpy.ops.export_scene.gltf(filepath=B+"/out/"+KIND+".glb",export_format="GLB",export_yup=True,export_apply=True,export_tangents=True,export_image_format="JPEG",export_image_quality=92)
