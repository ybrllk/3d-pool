# ---------------------------------------------------------------- the drop: lining, a cup, and three rods the balls roll out on. RODS: rods, their end, strap, thickness, how far from the end of the table
for P in pockets:
    sx,sz=P['sx'],P['sz']; bx,bz,br=P['back']
    n=48; rows=[[(bx+r*math.cos(2*PI*k/n),y,bz+r*math.sin(2*PI*k/n)) for k in range(n+1)] for r,y in((br-.0004,-.004),(br-.0004,-.060),(br-.002,-.100),(br-.010,-.128),(br-.028,-.140),(.0,-.142))]
    grid("Lining",rows,[[(k/n*2.4,j*.4) for k in range(n+1)] for j in range(6)],"liner",50,(0,1,0))
    grid("Lining",[[(bx+r*math.cos(2*PI*k/n),-.0605,bz+r*math.sin(2*PI*k/n)) for k in range(n+1)] for r in(br-.0015,br+.004)],[[(k/n*2.4,j*.1) for k in range(n+1)] for j in range(2)],"liner",50,(0,1,0)) # Its lip: nothing to see between it and the bed
    # The hole in the bed is wider than the cup, towards the table: a dark floor there, or one sees the leg
    ox,oz=(sx*.70711,sz*.70711) if P["corner"] else (sx,0); f=lambda o,t: (bx+ox*o-oz*t,bz+oz*o+ox*t)
    moon=P["hole"].buffer(.004,quad_segs=6).simplify(.0003).difference(Point(bx,bz).buffer(br-.0015,quad_segs=12)).intersection(Polygon([f(-.3,-.3),f(-.3,.3),f(br*.3,.3),f(br*.3,-.3)]))
    for m in(moon.geoms if hasattr(moon,"geoms") else [moon]):
        q=list(m.exterior.coords)[:-1]; o=obj("Well",[(x,-.0655,z) for x,z in q],[tuple(range(len(q)))],[(x/.12,z/.12) for x,z in q],"liner",0)
        if o.data.polygons[0].normal.z<0: o.data.flip_normals()
    low=FLOOR[0 if P["corner"] else 1]
    if low: # Where the frame runs through the cup: a floor above it
        grid("Well",[[(bx+r*math.cos(2*PI*k/n),low,bz+r*math.sin(2*PI*k/n)) for k in range(n+1)] for r in(br+.0025,0)],[[(k/n*2.4,j*.4) for k in range(n+1)] for j in range(2)],"liner",50,(0,1,0))
    # Whatever wood stands where the cup hangs makes room for it
    cup=tube("Cup",[(bx,-.150,bz),(bx,-.040,bz)],br+.002,"liner",48); lo,hi=(bx-br,-bz-br,-.142),(bx+br,-bz+br,-.045)
    for o in [o for o in sc.objects if o.type=="MESH" and o.name.split(".")[0] in("Under","Post","Block","PostFoot")]:
        v=[tuple(p.co) for p in o.data.vertices]
        if any(min(p[a] for p in v)>=hi[a] or max(p[a] for p in v)<=lo[a] for a in range(3)): continue
        own=o.data.materials[0]; k=o.modifiers.new("cup","BOOLEAN"); k.object=cup; k.operation="DIFFERENCE"; k.solver="EXACT"; k.material_mode="INDEX"; apply(o); o.data.materials.clear(); o.data.materials.append(own)
    bpy.data.objects.remove(cup)
    if not RODS: continue
    z0,go,x=(sz*(HZ-RODS[4]),-sz,sx*(HX-.052)) if P["corner"] else (0,1,sx*(HX-.052))
    before=set(sc.objects)
    for k in(-1,0,1):
        dx=k*.024; lo=.012 if k==0 else 0
        pts=[(x+dx,-.075-(.125+lo)*math.sin(PI/2*i/14),z0-go*.045+go*.075*(1-math.cos(PI/2*i/14))) for i in range(15)]+[(x+dx,-.206-lo,z0+go*.22),(x+dx,-.212-lo,z0+go*.42),(x+dx,-.204-lo,z0+go*.438),(x+dx,-.190-lo,z0+go*.445)]
        tube("Rod",pts,RODS[3],RODS[0],12)
    tube("RodEnd",[(x-.030,-.194,z0+go*.445),(x+.030,-.194,z0+go*.445)],.0056,RODS[1],14)
    cube("Strap",(x,-.136,z0+go*.445),(.011,.060,.0016),RODS[2],.001,(.12,.12))
    if not P["corner"]:
        for o in set(sc.objects)-before: o["one_way"]=1 # Runs to one end only: not the same on both halves
