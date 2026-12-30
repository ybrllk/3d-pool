# Builds the table as a Blender model. Game axes (x, y up, z) -> Blender (x, -z, y)
import bpy, json, math, sys, random
import numpy as np
from mathutils import Vector, Matrix, Quaternion
from shapely.geometry import Polygon, box, Point
B=sys.argv[1]; SIZE=sys.argv[2] if len(sys.argv)>2 else "pro"; GAME=len(sys.argv)>2 # build.py <here> [pro|club|standard]: with a size, only the table
g=json.load(open(f"{B}/geo/{SIZE}.json"))
bpy.ops.wm.read_factory_settings(use_empty=True)
sc=bpy.context.scene; PI=math.pi
HX,HZ=g["ow"]/2,g["ol"]/2; TOP=g["top"]; FL=g["floor"]; RND=.105; CX,CZ=g["w"]/2+.050,g["l"]/2+.050
G=lambda x,y,z:(x,-z,y)
# ---------------------------------------------------------------- materials
def img(n,data=False):
    i=bpy.data.images.load(f"{B}/tex/{n}.png",check_existing=True)
    if data: i.colorspace_settings.name="Non-Color"
    return i
def mat(name,col=(1,1,1),rough=.5,metal=0,tex=None,nrm=None,rtex=None,ns=1.0,coat=0,coatr=.08,sheen=0):
    m=bpy.data.materials.new(name); m.use_nodes=True; nt=m.node_tree; p=nt.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value=(*col,1); p.inputs["Roughness"].default_value=rough; p.inputs["Metallic"].default_value=metal
    def t(n,d):
        q=nt.nodes.new("ShaderNodeTexImage"); q.image=img(n,d); return q
    if tex: nt.links.new(t(tex,False).outputs[0],p.inputs["Base Color"])
    if rtex:
        q=t(rtex,True); s=nt.nodes.new("ShaderNodeSeparateColor"); nt.links.new(q.outputs[0],s.inputs[0]); nt.links.new(s.outputs[1],p.inputs["Roughness"])
        if metal: nt.links.new(s.outputs[2],p.inputs["Metallic"])
    if nrm:
        q=t(nrm,True); n=nt.nodes.new("ShaderNodeNormalMap"); n.inputs[0].default_value=ns; nt.links.new(q.outputs[0],n.inputs[1]); nt.links.new(n.outputs[0],p.inputs["Normal"])
    if coat: p.inputs["Coat Weight"].default_value=coat; p.inputs["Coat Roughness"].default_value=coatr
    if sheen: p.inputs["Sheen Weight"].default_value=sheen; p.inputs["Sheen Roughness"].default_value=.45; p.inputs["Sheen Tint"].default_value=(.35,.9,.35,1)
    return m
M=dict(
 cloth=mat("Cloth",tex="cloth",nrm="cloth_n",ns=.6,rough=.95,sheen=.05),
 wood=mat("RailWood",tex="wood",rtex="wood_r",nrm="wood_n",ns=.5,coat=1,coatr=.05),
 panel=mat("Panel",(.13,.006,.010),.26,coat=.8,coatr=.06),
 leather=mat("Leather",tex="leather",nrm="leather_n",rtex="leather_r",ns=.7),
 liner=mat("PocketLining",(.012,.009,.008),.62,nrm="leather_n",ns=.8),
 silver=mat("Silver",(.7,.69,.66),.34,1,tex="silver",rtex="silver_r",nrm="silver_n",ns=.4),
 gold=mat("Gold",(.80,.50,.17),.24,1),
 goldsatin=mat("GoldSatin",(.72,.44,.15),.36,1),
 black=mat("BlackLacquer",(.008,.008,.010),.22,coat=.6),
 under=mat("Underside",(.004,.004,.004),.9),
 pearl=mat("Pearl",(.86,.84,.78),.16,coat=1),
 thread=mat("Thread",(.30,.17,.08),.7),
 maple=mat("Maple",tex="maple",rough=.24,coat=.7),
 ivory=mat("Ferrule",(.86,.83,.74),.25), tip=mat("Tip",(.05,.16,.32),.9), line=mat("Line",(.72,.80,.66),.9),
 floor=mat("Floor",tex="floor",rtex="floor_r",nrm="floor_n",ns=.22), carpet=mat("Carpet",tex="carpet",nrm="carpet_n",rough=.98,ns=.18),
 wall=mat("Wall",(.018,.035,.030),.75), wains=mat("Wainscot",(.060,.020,.010),.35,coat=.4),
)
for b in range(16): M[f"b{b}"]=mat(f"Ball{b}",tex=f"ball{b}",rough=.09,coat=1,coatr=.02)
# ---------------------------------------------------------------- mesh helpers
def obj(name,v,f,uv,m,smooth=40):
    me=bpy.data.meshes.new(name); me.from_pydata([G(*p) for p in v],[],f); me.materials.append(M[m])
    if uv is not None:
        l=me.uv_layers.new(name="UVMap")
        for poly in me.polygons:
            for k,li in enumerate(poly.loop_indices): l.data[li].uv=uv[me.loops[li].vertex_index] if not callable(uv) else (0,0)
    me.validate(); me.update(); o=bpy.data.objects.new(name,me); sc.collection.objects.link(o); finish(o,smooth); return o
def finish(o,smooth):
    import bmesh
    bm=bmesh.new(); bm.from_mesh(o.data); bmesh.ops.remove_doubles(bm,verts=bm.verts,dist=2e-6); bmesh.ops.recalc_face_normals(bm,faces=bm.faces); bm.to_mesh(o.data); bm.free()
    if smooth: 
        for p in o.data.polygons: p.use_smooth=True
        o.data.set_sharp_from_angle(angle=math.radians(smooth))
def grid(name,rows,uv,m,smooth=40,face=None,thick=0):
    "rows of points; face: a point the outside looks away from or a vector"
    R,C=len(rows),len(rows[0]); v=[p for r in rows for p in r]
    f=[(r*C+c,r*C+c+1,(r+1)*C+c+1,(r+1)*C+c) for r in range(R-1) for c in range(C-1)]
    o=obj(name,v,f,[q for r in uv for q in r],m,smooth)
    if face is not None: # check which way it looks
        d=0; F=Vector(G(*face)); 
        for p in o.data.polygons: d+=p.normal.dot(F)*p.area
        if d<0: o.data.flip_normals()
    if thick:
        k=o.modifiers.new("t","SOLIDIFY"); k.thickness=thick; k.offset=-1; apply(o)
    return o
def apply(o):
    dg=bpy.context.evaluated_depsgraph_get(); me=bpy.data.meshes.new_from_object(o.evaluated_get(dg)); o.modifiers.clear(); o.data=me
def bevel(o,w,seg=3,ang=30):
    k=o.modifiers.new("b","BEVEL"); k.width=w; k.segments=seg; k.limit_method="ANGLE"; k.angle_limit=math.radians(ang); k.harden_normals=True; apply(o); return o
def boxuv(o,scale,along=None):
    me=o.data; l=me.uv_layers.get("UVMap") or me.uv_layers.new(name="UVMap")
    for p in me.polygons:
        n=p.normal
        for li in p.loop_indices:
            c=me.vertices[me.loops[li].vertex_index].co
            a=(c.x,c.y) if abs(n.z)>.5 else ((c.y,c.z) if abs(n.x)>abs(n.y) else (c.x,c.z))
            if along=="z" and abs(n.z)>.5: a=(c.y,c.x)
            l.data[li].uv=(a[0]/scale[0],a[1]/scale[1])
def plate(name,poly,top,thick,bev,m,seg=5,uv=(.2,.2),along=None):
    "flat piece with a rounded edge, cut from a 2D outline (x, z)"
    objs=[]
    for i,pg in enumerate(poly.geoms if hasattr(poly,"geoms") else [poly]):
        cu=bpy.data.curves.new(name,"CURVE"); cu.dimensions="2D"; cu.fill_mode="BOTH"; cu.extrude=thick/2-bev; cu.bevel_depth=bev; cu.bevel_resolution=seg; cu.offset=-bev
        for ring in [pg.exterior,*pg.interiors]:
            c=list(ring.coords)[:-1]; s=cu.splines.new("POLY"); s.points.add(len(c)-1); s.use_cyclic_u=True
            for q,(x,z) in zip(s.points,c): q.co=(x,-z,0,1)
        t=bpy.data.objects.new(name,cu); sc.collection.objects.link(t); dg=bpy.context.evaluated_depsgraph_get()
        me=bpy.data.meshes.new_from_object(t.evaluated_get(dg)); bpy.data.objects.remove(t); me.transform(Matrix.Translation((0,0,top-thick/2)))
        me.materials.clear(); me.materials.append(M[m]); o=bpy.data.objects.new(name,me); sc.collection.objects.link(o); finish(o,35); 
        o.data.update(); boxuv(o,uv,along); objs.append(o)
    return objs
def outline(hx,hz,r,n=20):
    p=[]
    for sx,sz,a0 in((1,1,0),(-1,1,PI/2),(-1,-1,PI),(1,-1,1.5*PI)):
        for i in range(n+1):
            a=a0+PI/2*i/n; p.append((sx*(hx-r)+r*math.cos(a),sz*(hz-r)+r*math.sin(a),math.cos(a),math.sin(a)))
    return p
def ring(name,prof,m,hx=HX,hz=HZ,r=RND,uv=(.5,.5),smooth=40):
    "a profile (out, y) carried round the table"
    rows=[];uvs=[]; o=outline(hx,hz,r); o.append(o[0]); L=[0]
    for a,b in zip(o,o[1:]): L.append(L[-1]+math.hypot(a[0]-b[0],a[1]-b[1]))
    V=[0]
    for a,b in zip(prof,prof[1:]): V.append(V[-1]+math.hypot(a[0]-b[0],a[1]-b[1]))
    for (d,y),v in zip(prof,V): rows.append([(x+nx*d,y,z+nz*d) for x,z,nx,nz in o]); uvs.append([(l/uv[0],v/uv[1]) for l in L])
    ob=grid(name,rows,uvs,m,smooth); 
    s=sum((Vector((p.center.x,p.center.y,0)).normalized().dot(p.normal))*p.area for p in ob.data.polygons)
    if s<0: ob.data.flip_normals()
    return ob
def tube(name,pts,r,m,n=12,cap=True):
    pts=[Vector(p) for p in pts]; rows=[]; uvs=[]; up=Vector((0,1,0)); L=0
    rs=r if isinstance(r,(list,tuple)) else [r]*len(pts)
    t0=(pts[1]-pts[0]).normalized(); a=t0.orthogonal().normalized()
    for i,p in enumerate(pts):
        t=(pts[min(i+1,len(pts)-1)]-pts[max(i-1,0)]).normalized(); a=(a-t*a.dot(t)).normalized(); b=t.cross(a)
        if i: L+=(p-pts[i-1]).length
        rows.append([tuple(p+(a*math.cos(2*PI*k/n)+b*math.sin(2*PI*k/n))*rs[i]) for k in range(n+1)]); uvs.append([(L,k/n) for k in range(n+1)])
    if cap: rows=[[tuple(pts[0])]*(n+1)]+rows+[[tuple(pts[-1])]*(n+1)]; uvs=[uvs[0]]+uvs+[uvs[-1]]
    o=grid(name,rows,uvs,m,50)
    c=Vector(G(*pts[len(pts)//2])); 
    return o
def cube(name,c,h,m,bev=.002,uv=(.5,.5)):
    v=[(c[0]+sx*h[0],c[1]+sy*h[1],c[2]+sz*h[2]) for sx in(-1,1) for sy in(-1,1) for sz in(-1,1)]
    f=[(0,1,3,2),(4,6,7,5),(0,4,5,1),(2,3,7,6),(0,2,6,4),(1,5,7,3)]
    o=obj(name,v,f,None,m,0); 
    if bev: bevel(o,bev,3)
    boxuv(o,uv); return o
# ---------------------------------------------------------------- the pocket cuts, from the game's own numbers
def arc(c,r,a0,a1,n): return [(c[0]+r*math.cos(a0+(a1-a0)*i/n),c[1]+r*math.sin(a0+(a1-a0)*i/n)) for i in range(n+1)]
wrap=lambda a:(a+PI)%(2*PI)-PI
pockets=[]
for i,(mx,mz,dx,dz,dr,cor) in enumerate(g["pockets"]):
    t=[w for w in g["throats"] if w[6]==i]; bx,bz,ox,oz,br,_=g["backs"][i]
    A,Bt=t[0],t[1]; a0=math.atan2(A[3]-bz,A[2]-bx); a1=math.atan2(Bt[3]-bz,Bt[2]-bx); mid=math.atan2(oz,ox)
    d0,d1=wrap(a0-mid),wrap(a1-mid)
    cut=[(A[0],A[1])]+arc((bx,bz),br,mid+d0,mid+d1,60)+[(Bt[0],Bt[1])]
    pockets.append(dict(cut=cut,back=(bx,bz,br),drop=(dx,dz,dr),corner=bool(cor),sx=1 if mx>0 else -1,sz=(1 if mz>0 else -1) if cor else 1))
def dense(p,s=.0012):
    o=[]
    for a,b in zip(p,p[1:]):
        n=max(1,int(math.hypot(a[0]-b[0],a[1]-b[1])/s)); o+=[(a[0]+(b[0]-a[0])*i/n,a[1]+(b[1]-a[1])*i/n) for i in range(n)]
    return o+[p[-1]]
# ---------------------------------------------------------------- bed
bed=box(-CX-.03,-CZ-.03,CX+.03,CZ+.03)
for p in pockets:
    dx,dz,dr=p["drop"]; bx,bz,br=p["back"]; ox,oz=(p["sx"]*.70711,p["sz"]*.70711) if p["corner"] else (p["sx"],0)
    half=Polygon([(bx-oz*.2-ox*.008,bz+ox*.2-oz*.008),(bx+oz*.2-ox*.008,bz-ox*.2-oz*.008),(bx+oz*.2+ox*.3,bz-ox*.2+oz*.3),(bx-oz*.2+ox*.3,bz+ox*.2+oz*.3)])
    hole=Point(dx,dz).buffer(dr,quad_segs=24).union(Point(bx,bz).buffer(br+.006,quad_segs=24).intersection(half)).convex_hull
    bed=bed.difference(hole)
plate("Bed",bed,0,.030,.010,"cloth",6,(.2,.2))
if not GAME: cube("HeadLine",(0,.0002,g["head"]),(g["w"]/2,.0002,.0012),"line",0)
if not GAME: tube("FootSpot",[(0,0,g["foot"]),(0,.0004,g["foot"])],.006,"line",24)
# ---------------------------------------------------------------- cushions
for ri,(ax,az,bx,bz,nx,nz) in enumerate(g["rails"]):
    def end(ex,ez):
        k=min(g["knuckles"],key=lambda k:abs(math.hypot(ex-k[0],ez-k[1])-k[2])+ (0 if abs((ex-k[0])*nx+(ez-k[1])*nz-k[2])<1e-3 else 9))
        t=min((w for w in g["throats"] if w[6]==k[3]),key=lambda w:abs(math.hypot(w[0]-k[0],w[1]-k[1])-k[2]))
        a0=math.atan2(ez-k[1],ex-k[0]); d=wrap(math.atan2(t[1]-k[1],t[0]-k[0])-a0)
        l=math.hypot(t[2]-t[0],t[3]-t[1]); u=((t[2]-t[0])/l,(t[3]-t[1])/l); far=.11
        return [((ex),(ez))]+arc((k[0],k[1]),k[2],a0,a0+d,16)[1:]+[(t[0]+u[0]*far*q/24,t[1]+u[1]*far*q/24) for q in range(1,25)]
    e0=end(ax,az)[::-1]; e1=end(bx,bz); n=60
    path=e0+[(ax+(bx-ax)*i/n,az+(bz-az)*i/n) for i in range(1,n)]+e1
    long=abs(nx)>.5
    deep=lambda p:(abs(p[0])-CX) if long else (abs(p[1])-CZ)
    keep=[]
    for a,b in zip(path,path[1:]+[path[-1]]): # Up to the wood, not a step short of it
        if deep(a)<-.0006: keep.append(a)
        if (deep(a)<-.0006)!=(deep(b)<-.0006): t=(-.0006-deep(a))/(deep(b)-deep(a)); keep.append((a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t))
    path=keep
    # Round a tight jaw the foot cannot go further in than the middle of its circle
    def room(p):
        o=9
        for k in g["knuckles"]: o=min(o,.55*k[2]+max(0,math.hypot(p[0]-k[0],p[1]-k[1])-k[2]-.0005)*.3)
        return o
    room=[room(p) for p in path]
    nrm=[]
    for i,p in enumerate(path):
        a,b=path[max(i-1,0)],path[min(i+1,len(path)-1)]; t=Vector((b[0]-a[0],b[1]-a[1])).normalized(); q=Vector((-t.y,t.x)); 
        nrm.append(q if q.dot(Vector((-nx,-nz)))>=-1e-6 or i in(0,len(path)-1) else q)
    s=1 if nrm[len(nrm)//2].dot(Vector((-nx,-nz)))>0 else -1; nrm=[q*s for q in nrm]
    ny=g["nose"]
    prof=[(.016,.0),(.011,.012),(.0062,.022),(.0030,.0290),(.0012,.0325),(.0003,.0350),(0,ny),(.0005,.0382),(.0018,.0396),(.0038,.0407)]
    # A ball stops where its middle is a radius from the line; the nose is higher up, where the ball is narrower
    reach=g["r"]-math.sqrt(g["r"]**2-(ny-g["r"])**2); prof=[(d-reach*min(1,y/ny),y) for d,y in prof]
    rows=[];uvs=[];L=0
    ls=[0]
    for a,b in zip(path,path[1:]): ls.append(ls[-1]+math.hypot(a[0]-b[0],a[1]-b[1]))
    cl=lambda x,z:(max(-CX,min(CX,x)),max(-CZ,min(CZ,z)))
    V=0
    for j,(d,y) in enumerate(prof):
        rows.append([(*cl(p[0]+q.x*min(d,m),p[1]+q.y*min(d,m)),y) for p,q,m in zip(path,nrm,room)]); uvs.append([(l/.2,V/.2) for l in ls]); V+=.004
    for h in range(1,9):
        t=h/8; r=[]
        for p,q in zip(path,nrm):
            a=cl(p[0]+q.x*prof[-1][0],p[1]+q.y*prof[-1][0]); bk=(-nx*CX,a[1]) if long else (a[0],-nz*CZ)
            r.append((a[0]+(bk[0]-a[0])*t,a[1]+(bk[1]-a[1])*t,.0407+(.0478-.0407)*math.sin(t*PI/2)))
        rows.append(r); uvs.append([(l/.2,(V+.045*t)/.2) for l in ls])
    rows=[[(x,y,z) for x,z,y in r] for r in rows]
    grid(f"Cushion{ri}",rows,uvs,"cloth",50,(nx*.3,1,nz*.3))
# ---------------------------------------------------------------- rails of polished wood, pearl diamonds
outer=Polygon([(p[0],p[1]) for p in outline(HX,HZ,RND)])
wood=outer.difference(box(-CX-.0008,-CZ-.0008,CX+.0008,CZ+.0008))
past_=lambda q:max(abs(q[0])-CX,abs(q[1])-CZ)>=-.001
cc=[q for p in pockets if p["corner"] for q in dense(p["cut"]) if past_(q)]; cm=[q for p in pockets if not p["corner"] for q in dense(p["cut"]) if past_(q)]
cz=min(1.2430,min(abs(q[1]) for q in cc)-.013); cx=min(.6050,min(abs(q[0]) for q in cc)-.013); sz_=max(.066,max(abs(q[1]) for q in cm)+.013) # Wide enough for the cut
print("LEATHER",cz,cx,sz_)
LAP=.009 # The wood runs on under the end of the leather, so that no gap shows where they meet
wood=wood.difference(box(-2,-sz_+LAP,2,sz_-LAP))
for sx in(-1,1):
    for sz in(-1,1): a,c=sorted((sx*(cx+LAP),sx*2)),sorted((sz*(cz+LAP),sz*2)); wood=wood.difference(box(a[0],c[0],a[1],c[1]))
for pg in wood.geoms:
    x0,z0,x1,z1=pg.bounds; plate("Rail",pg,TOP,.036,.0085,"wood",7,(1.2,.3),"z" if z1-z0>x1-x0 else None)
def diamond(x,z,rot):
    a,b=.0115,.0062; a,b=(b,a) if rot else (a,b); plate("Diamond",Polygon([(x-a,z),(x,z-b),(x+a,z),(x,z+b)]),TOP+.0006,.004,.0004,"pearl",2)
for sx in(-1,1):
    for k in(-3,-2,-1,1,2,3): diamond(sx*(CX+.044),k*g["l"]/8,True)
for sz in(-1,1):
    for k in(-1,0,1): diamond(k*g["w"]/4,sz*(CZ+.044),False)
# ---------------------------------------------------------------- body: groove, silver band, lacquer, panel, gold foot
ring("Groove",[(-.030,.0145),(-.012,.0145),(-.012,.006),(-.004,.006)],"black")
band=[(-.004,.0065),(-.0015,.0060),(-.0005,.0035)]+[(-.0005+.0022*math.sin(PI*i/12),.0035-.0535*i/12) for i in range(13)]+[(-.0015,-.0525),(-.004,-.0535)]
ring("SilverBand",band,"silver",uv=(.5,.12))
for y in(.0010,-.0478): ring("BandBead",[(.0008,y+.0028)]+[(.0010+.0026*math.sin(PI*i/8),y+.0026*math.cos(PI*i/8)) for i in range(9)]+[(.0008,y-.0028)],"gold")
PLATE=(.054,.0165,-.0233) # Half width, half height, middle: the game puts the name on these (kPlate* in table_mesh.cpp)
for s in(-1,1):
    cube("Plate",(0,PLATE[2],s*(HZ+.0012)),(PLATE[0],PLATE[1],.0022),"gold",.0010)
    cube("PlateSide",(s*(HX+.0012),PLATE[2],g["l"]/4),(.0022,PLATE[1],PLATE[0]),"gold",.0010)["one_way"]=1
ring("Lacquer",[(-.004,-.0535),(.001,-.0545),(.003,-.0575),(.003,-.0640),(.001,-.0675),(-.005,-.0690),(-.007,-.0720),(-.012,-.0755),(-.030,-.0775),(-.130,-.0775)],"black")
ph=dict(hx=HX-.100,hz=HZ-.100,r=.035)
ring("Panel",[(0,y) for y in (-.077,-.094,-.100,-.110,-.138,-.166,-.176,-.183,-.190)],"panel",**ph) # Rows where it shows: its edges are dark, behind the mouldings
ring("Crown",[(0,-.0775),(.016,-.0775),(.016,-.0830),(.011,-.0850),(.0085,-.0890),(.0035,-.0925),(0,-.0930)],"goldsatin",**ph)
ring("Foot",[(0,-.184),(.004,-.1845),(.0075,-.1880),(.0075,-.1905),(.012,-.1925),(.0165,-.1965),(.0165,-.2110),(.013,-.2150),(.0085,-.2165),(.0065,-.2230),(-.004,-.2310),(-.09,-.2310)],"goldsatin",**ph)
cube("Under",(0,-.10,0),(HX-.125,.012,HZ-.125),"under",0)
LX,LZ=HX-.172,HZ-.175; PO=.078
def frame(a0,a1,side,s):
    "a gold bead with notched corners let into the panel"
    y0,y1=-.1745,-.1015; e=.014; f=(HX-.100+.0012) if side else (HZ-.100+.0012)
    c=[(a0,y0+e),(a0+e,y0+e),(a0+e,y0),(a1-e,y0),(a1-e,y0+e),(a1,y0+e),(a1,y1-e),(a1-e,y1-e),(a1-e,y1),(a0+e,y1),(a0+e,y1-e),(a0,y1-e),(a0,y0+e)]
    P=[(s*f,y,q) if side else (q,y,s*f) for q,y in c]
    for a,b in zip(P,P[1:]): tube("Bead",[a,b],.0026,"gold",10)
    w=.026; m=(a0+a1)/2
    r=[(m-w,-.138),(m,-.138+w*.75),(m+w,-.138),(m,-.138-w*.75),(m-w,-.138)]; P=[(s*f,y,q) if side else (q,y,s*f) for q,y in r]
    for a,b in zip(P,P[1:]): tube("Bead",[a,b],.0020,"gold",8)
for s in(-1,1):
    frame(PO+.04,LZ-PO-.04,True,s); frame(-LZ+PO+.04,-PO-.04,True,s); frame(-LX+PO+.04,LX-PO-.04,False,s)
# ---------------------------------------------------------------- legs: eight-sided, crisp edges
key=[(.0,.0),(.088,.0),(.088,.030),(.080,.037),(.080,.044),(.074,.052),(.074,.060),(.083,.070),(.086,.084),(.083,.098),(.070,.108),(.064,.120),(.0665,.150),(.0715,.215),(.0755,.290),
 (.0755,.300),(.0695,.306),(.0695,.314),(.0765,.322),(.0765,.336),(.066,.348),(.056,.366),(.0505,.392),(.0500,.420),(.054,.446),(.060,.462),(.060,.470),(.055,.476),(.055,.484),(.062,.500),(.073,.545),(.084,.605),(.0925,.665),(.0970,.720),(.0970,.765),(.0915,.800),(.080,.826),(.066,.842),(.061,.852),(.061,.862),(.073,.870),(.084,.884),(.088,.904),(.088,.930),(.084,.950),(.073,.964),(.066,.970),(.066,.978),(.074,.984),(.074,1.0)]
pf=-.240; H=pf-FL
for sx in(-1,1):
    for z in(-LZ,0,LZ):
        n=8; rows=[];uvs=[]
        for r,h in key:
            rr=r/math.cos(PI/8)*.985; rows.append([(sx*LX+rr*math.cos(PI/8+2*PI*k/n),FL+h*H,z+rr*math.sin(PI/8+2*PI*k/n)) for k in range(n+1)]); uvs.append([(k/n,h) for k in range(n+1)])
        o=grid("Leg",rows,uvs,"goldsatin",0); 
        k=o.modifiers.new("b","BEVEL"); k.width=.0045; k.segments=3; k.limit_method="ANGLE"; k.angle_limit=math.radians(38); apply(o)
        for p in o.data.polygons: p.use_smooth=True
        o.data.set_sharp_from_angle(angle=math.radians(28))
        if sum((Vector((p.center.x-sx*LX,p.center.y+z,0))).dot(p.normal)*p.area for p in o.data.polygons)<0: o.data.flip_normals()
        cube("Post",(sx*LX,(-.0785+pf)/2,z),(PO,(-.0785-pf)/2,PO),"goldsatin",.005)
        cube("PostFoot",(sx*LX,pf+.004,z),(PO+.007,.009,PO+.007),"goldsatin",.004)
        for q in([(1,0)] if z==0 else [(1,0),(0,1)]):
            u=(sx*(PO+.0005),0) if q[0] else (0,(1 if z>0 else -1)*(PO+.0005)); c=(sx*LX+u[0],-.150,z+u[1])
            h=(.0025,.050,.052) if q[0] else (.052,.050,.0025); cube("PostPanel",c,h,"panel",.0015)
            for i in range(4):
                e=.055 if i<2 else .053; s=1 if i%2 else -1; t=.0033
                P=[(-.055,s*.053),(.055,s*.053)] if i<2 else [(s*.055,-.053),(s*.055,.053)]
                tube("Bead",[(c[0]+(sx*.002 if q[0] else a),c[1]+y,c[2]+(a if q[0] else (1 if z>0 else -1)*.002)) for a,y in P],t,"gold",10)
        tube("Glide",[(sx*LX,FL-.001,z),(sx*LX,FL+.004,z)],.095,"black",32)
# ---------------------------------------------------------------- white leather, one skin from the pocket over the rail and down
def walk(p,sh):
    L=[0]
    for a,b in zip(p,p[1:]): L.append(L[-1]+math.hypot(a[0]-b[0],a[1]-b[1]))
    o=[];i=1
    for s in sh:
        d=s*L[-1]
        while i+1<len(p) and L[i]<d: i+=1
        t=max(0,min(1,(d-L[i-1])/max(1e-9,L[i]-L[i-1]))); o.append((p[i-1][0]+(p[i][0]-p[i-1][0])*t,p[i-1][1]+(p[i][1]-p[i-1][1])*t))
    return o,L[-1]
for P in pockets:
    past=lambda q:max(abs(q[0])-CX,abs(q[1])-CZ)
    c=[q for q in dense(P["cut"]) if past(q)>=0]; sx,sz=P["sx"],P["sz"]
    onlong=lambda q:abs(q[0])-CX>abs(q[1])-CZ
    if P["corner"]:
        if not onlong(c[0]): c=c[::-1]
        inn=[(sx*CX,sz*cz)]+c+[(sx*cx,sz*CZ)]
        out=[(sx*HX,sz*cz)]+[(sx*(HX-RND+RND*math.cos(PI/2*i/40)),sz*(HZ-RND+RND*math.sin(PI/2*i/40))) for i in range(41)]+[(sx*cx,sz*HZ)]
    else:
        if c[0][1]>0: c=c[::-1]
        inn=[(sx*CX,-sz_)]+c+[(sx*CX,sz_)]; out=[(sx*HX,-sz_),(sx*HX,sz_)]
    N=150 if P["corner"] else 90; sh=[i/N for i in range(N+1)]
    pi_,Li=walk(inn,sh); po,Lo=walk(out,sh)
    def outw(q):
        a,b=abs(q[0])-(HX-RND),abs(q[1])-(HZ-RND)
        if not P["corner"] or b<=0: return (sx,0)
        if a<=0: return (0,sz)
        l=math.hypot(a,b); return (sx*a/l,sz*b/l)
    bx,bz,br=P["back"]
    def ends(i): e=min(i,N-i)/N*Lo; return min(1,max(0,e/.012))
    def soft(t): return math.sqrt(max(0,1-(1-t)**2))
    rows=[]; uvs=[]; vv=0; last=None
    def add(f,dv):
        global_v=dv; rows.append([f(i) for i in range(N+1)]); uvs.append([(sh[i]*Lo/.12,global_v/.12) for i in range(N+1)])
    v=0
    for y in(-.060,-.040,-.020,.000,.020,.032): add(lambda i:(pi_[i][0],y if soft(ends(i))>-1 else y,pi_[i][1]),v); v+=.015
    # rolled lip, crown and rolled outer edge; the ends sink to the wood with a rounded edge
    crown=.0125
    dome=[(0,-.010),(.004,-.003),(.016,.0035),(.040,.0080),(.080,.0108),(.15,.0122),(.28,crown),(.42,crown+.0004),(.56,crown),(.70,.0118),(.82,.0102),(.91,.0072),(.965,.0035),(.992,-.001),(1.0,-.006)]
    for t,h in dome:
        def f(i,t=t,h=h):
            e=soft(ends(i)); y=TOP+(h if h<0 else h*e-.002*(1-e)); o=outw(po[i]); a=.0045*(1 if t>.9 else 0)*e
            return (pi_[i][0]+(po[i][0]-pi_[i][0])*t+o[0]*a,y,pi_[i][1]+(po[i][1]-pi_[i][1])*t+o[1]*a)
        add(f,v+t*.09)
    v+=.09
    def low(i): return -.052-(.040 if P["corner"] else .024)*math.sin(PI*sh[i])**.8
    K=16
    def skirt(i,t,lift=0):
        e=soft(ends(i)); o=outw(po[i]); y0=TOP-.009; y=y0+(low(i)-y0)*t; d=.0046+.0015*math.sin(PI*min(1,t*1.6))+.006*t**2.5+lift
        return (po[i][0]+o[0]*d*max(e,.35),y,po[i][1]+o[1]*d*max(e,.35))
    for k in range(1,K+1): add(lambda i,k=k:skirt(i,k/K),v+.11*k/K)
    grid("PocketLeather",rows,uvs,"leather",60,(sx*.5,1,sz*.5 if P["corner"] else 0),.0028)
    # piping along the lower edge and seams
    tube("Piping",[skirt(i,1,-.0012) for i in range(0,N+1)],.0024,"leather",10)
    def stitches(f,step,ln):
        pts=[Vector(f(i)) for i in range(N+1)]; q,_=None,None; L=[0]
        for a,b in zip(pts,pts[1:]): L.append(L[-1]+(b-a).length)
        d=.004
        def at(d):
            j=max(1,min(len(L)-1,next((k for k in range(len(L)) if L[k]>=d),len(L)-1))); return pts[j-1].lerp(pts[j],(d-L[j-1])/max(1e-9,L[j]-L[j-1]))
        while d+ln<L[-1]-.003: tube("Stitch",[at(d),at(d+ln*.5),at(d+ln)],[.0005,.00085,.0005],"thread",6); d+=step
    stitches(lambda i:skirt(i,.90 if P["corner"] else .88,.0003),.0062,.0042)
    stitches(lambda i:skirt(i,.17 if P["corner"] else .20,.0003),.0062,.0042)
    # the drop: lining, a cup, and three rods the balls roll out on
    n=48; rows=[[(bx+r*math.cos(2*PI*k/n),y,bz+r*math.sin(2*PI*k/n)) for k in range(n+1)] for r,y in((br-.0004,-.004),(br-.0004,-.060),(br-.002,-.100),(br-.010,-.128),(br-.028,-.140),(.0,-.142))]
    grid("Lining",rows,[[(k/n*2.4,j*.4) for k in range(n+1)] for j in range(6)],"liner",50,(0,1,0))
    grid("Lining",[[(bx+r*math.cos(2*PI*k/n),-.0605,bz+r*math.sin(2*PI*k/n)) for k in range(n+1)] for r in(br-.0015,br+.004)],[[(k/n*2.4,j*.1) for k in range(n+1)] for j in range(2)],"liner",50,(0,1,0)) # Its lip: nothing to see between it and the bed
    z0,go,x=(sz*(HZ-.085),-sz,sx*(HX-.052)) if P["corner"] else (0,1,sx*(HX-.052))
    before=set(sc.objects)
    for k in(-1,0,1):
        dx=k*.024; lo=.012 if k==0 else 0
        pts=[(x+dx,-.075-(.125+lo)*math.sin(PI/2*i/14),z0-go*.045+go*.075*(1-math.cos(PI/2*i/14))) for i in range(15)]+[(x+dx,-.206-lo,z0+go*.22),(x+dx,-.212-lo,z0+go*.42),(x+dx,-.204-lo,z0+go*.438),(x+dx,-.190-lo,z0+go*.445)]
        tube("Rod",pts,.0040,"gold",12)
    tube("RodEnd",[(x-.030,-.194,z0+go*.445),(x+.030,-.194,z0+go*.445)],.0056,"gold",14)
    cube("Strap",(x,-.136,z0+go*.445),(.011,.060,.0016),"liner",.001,(.12,.12))
    if not P["corner"]:
        for o in set(sc.objects)-before: o["one_way"]=1 # Runs to one end only: not the same on both halves
def picture_scene():
    global R,cam,eye,ball,seg,flat
    # ---------------------------------------------------------------- balls and cue
    R=g["r"]; random.seed(5); cam=json.load(open(B+"/cams.json"))
    eye=Vector(cam["hero"]["pos"])
    def ball(b,x,z,q):
        n,m=64,32; rows=[];uvs=[]
        for j in range(m+1):
            th=PI*j/m; rows.append([(R*math.sin(th)*math.cos(2*PI*k/n),R*math.cos(th),R*math.sin(th)*math.sin(2*PI*k/n)) for k in range(n+1)]); uvs.append([(1-k/n,1-j/m) for k in range(n+1)])
        rows=[[tuple(q@Vector(p)+Vector((x,R,z))) for p in r] for r in rows]
        o=grid(f"Ball{b}",rows,uvs,f"b{b}",60); c=Vector(G(x,R,z))
        if sum((p.center-c).dot(p.normal) for p in o.data.polygons)<0: o.data.flip_normals()
    for b,x,z in g["balls"][:16]:
        to=(eye-Vector((x,R,z))).normalized(); to=(to+Vector((random.uniform(-.5,.5),random.uniform(-.1,.55),random.uniform(-.4,.4)))).normalized()
        face=Vector((0,0,1)) # u=.25 on the picture looks along +z here
        q=face.rotation_difference(to); q=Quaternion(to,random.uniform(-.6,.6))@q; ball(b,x,z,q)
    cb=g["balls"][0]; a=math.radians(cam["cue"]["yaw"]); el=math.radians(5.5); d=Vector((math.sin(a)*math.cos(el),math.sin(el),math.cos(a)*math.cos(el)))
    tip=Vector((cb[1],R+.002,cb[2]))+d*(R+.016)
    def seg(n,a0,a1,r0,r1,m,k=2): tube(n,[tip+d*(a0+(a1-a0)*i/k) for i in range(k+1)],[r0+(r1-r0)*i/k for i in range(k+1)],m,32)
    seg("CueTip",0,.006,.0052,.0058,"tip"); seg("Ferrule",.006,.024,.0058,.0059,"ivory"); seg("Shaft",.024,.735,.0059,.0104,"maple",24)
    seg("Joint",.735,.750,.0106,.0107,"gold"); seg("Fore",.750,1.02,.0107,.0126,"black"); seg("Ring",1.02,1.026,.0129,.0129,"gold"); seg("Wrap",1.026,1.30,.0127,.0142,"liner"); seg("Ring",1.30,1.306,.0145,.0145,"gold"); seg("Butt",1.306,1.45,.0143,.0148,"black"); seg("Bumper",1.45,1.465,.0135,.012,"liner")
    # ---------------------------------------------------------------- hall
    def flat(n,x0,z0,x1,z1,y,m,s,whole=False):
        v=[(x0,y,z0),(x1,y,z0),(x1,y,z1),(x0,y,z1)]; uv=[(0,0),(1,0),(1,1),(0,1)] if whole else [(p[0]/s,p[2]/s) for p in v]
        o=obj(n,v,[(0,1,2,3)],uv,m,0)
        if o.data.polygons[0].normal.z<0: o.data.flip_normals()
    RM=(5.2,6.2); flat("Floor",-RM[0],-RM[1],RM[0],RM[1],FL-.004,"floor",2.4)
    flat("Carpet",-1.55,-2.2,1.55,2.2,FL+.0005,"carpet",1,True); cube("CarpetEdge",(0,FL-.003,0),(1.555,.003,2.205),"under",0)
    for i in range(4):
        X=i%2==0; s=1 if i<2 else -1; w=RM[1] if X else RM[0]; f=RM[0] if X else RM[1]
        def W(n,q,y,h,t,m,bv=.006,o=0): cube(n,(s*(f-o),y,q) if X else (q,y,s*(f-o)),(t,h[1],h[0]) if X else (h[0],h[1],t),m,bv,(1.2,.3))
        W("Wall",0,FL+1.7,(w,1.7),.03,"wall",0); W("Wains",0,FL+.55,(w,.55),.03,"wains",0,.03); W("Rail2",0,FL+1.12,(w,.035),.055,"wains",.01,.04); W("Skirting",0,FL+.08,(w,.08),.045,"wains",.01,.04)
        k=int(w*2/.9); 
        for j in range(k): W("Raised",-w+(j+.5)*2*w/k,FL+.60,(w/k-.09,.36),.018,"wains",.012,.065)
if not GAME: picture_scene()
# ---------------------------------------------------------------- join by material: few pieces for the game engine
by={}
for o in list(sc.objects):
    if o.type=="MESH": by.setdefault(o.data.materials[0].name+("_middle" if "one_way" in o else ""),[]).append(o)
tri=0
for n,l in by.items():
    with bpy.context.temp_override(active_object=l[0],selected_editable_objects=l,selected_objects=l,object=l[0]): bpy.ops.object.join()
    import bmesh
    bm=bmesh.new(); bm.from_mesh(l[0].data); bmesh.ops.dissolve_degenerate(bm,edges=bm.edges,dist=1e-6); bm.to_mesh(l[0].data); bm.free()
    k=l[0].modifiers.new("t","TRIANGULATE"); k.keep_custom_normals=True; apply(l[0])
    l[0].name=n; l[0].data.name=n; l[0].data.calc_loop_triangles(); tri+=len(l[0].data.loop_triangles)
print("TRIANGLES",tri,"PIECES",len(by))
bpy.ops.wm.save_as_mainfile(filepath=B+("/out/%s.blend"%SIZE if GAME else "/out/table.blend"))
if GAME: sys.exit()
for o in sc.objects: o.select_set(True)
bpy.ops.export_scene.gltf(filepath=B+"/out/table.glb",export_format="GLB",export_yup=True,export_apply=True,export_tangents=True,export_image_format="JPEG",export_image_quality=92)
