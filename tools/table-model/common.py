# Game axes (x, y up, z) -> Blender (x, -z, y)
import bpy, json, math, sys, random
import numpy as np
from mathutils import Vector, Matrix, Quaternion
from shapely.geometry import Polygon, box, Point
B=sys.argv[1]; KIND=sys.argv[2]; SIZE=sys.argv[3] if len(sys.argv)>3 else "pro"; GAME=len(sys.argv)>3 # With a size, only the table
g=json.load(open(f"{B}/geo/{KIND}_{SIZE}.json"))
bpy.ops.wm.read_factory_settings(use_empty=True)
sc=bpy.context.scene; PI=math.pi
HX,HZ=g["ow"]/2,g["ol"]/2; TOP=g["top"]; FL=g["floor"]; RND={"chinese":.105,"snooker":.135,"american":.090}[KIND]; CX,CZ=g["w"]/2+.050,g["l"]/2+.050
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
    if sheen: p.inputs["Sheen Weight"].default_value=sheen; p.inputs["Sheen Roughness"].default_value=.45; p.inputs["Sheen Tint"].default_value=((.35,.6,1,1) if KIND=="american" else (.35,.9,.35,1))
    return m
M=dict(
 cloth=mat("Cloth",tex={"chinese":"cloth","snooker":"cloth_snooker","american":"cloth_blue"}[KIND],nrm="cloth_n" if KIND=="chinese" else "cloth_fine_n",ns=.6 if KIND=="chinese" else .5,rough=.95,sheen=.05),
 mahog=mat("Mahogany",tex="mahogany",rtex="mahogany_r",nrm="mahogany_n",ns=.25,coat=1,coatr=.09), tan=mat("TanLeather",tex="tan",nrm="leather_n",rtex="leather_r",ns=.7),
 goldpaint=mat("GoldPaint",(.84,.375,.050),.34,.62,coat=.6,coatr=.14), darkwood=mat("DarkMould",(.030,.010,.008),.20,coat=1,coatr=.06), iron=mat("Iron",(.030,.030,.034),.34,.9), brass=mat("Brass",(.78,.52,.20),.22,1),
 charcoal=mat("Charcoal",tex="charcoal",rtex="charcoal_r",nrm="charcoal_n",ns=.10,coat=.25,coatr=.25), alu=mat("Aluminium",(.62,.63,.65),.30,1,rtex="silver_r",nrm="silver_n",ns=.35), rubber=mat("Rubber",(.012,.012,.013),.42,nrm="leather_n",ns=.12), satin=mat("BlackSatin",(.011,.011,.013),.33,coat=.35,coatr=.22),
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
 **{f"s{i}":mat(f"Snooker{i}",c,.07,coat=1,coatr=.02) for i,c in enumerate([(.86,.83,.74),(.52,.008,.012),(.90,.62,.015),(.004,.17,.055),(.20,.065,.018),(.012,.085,.42),(.86,.30,.36),(.006,.006,.007)])},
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
MARGIN=.03 if KIND=="chinese" else .05; bed=box(-CX-MARGIN,-CZ-MARGIN,CX+MARGIN,CZ+MARGIN)
for p in pockets:
    dx,dz,dr=p["drop"]; bx,bz,br=p["back"]; ox,oz=(p["sx"]*.70711,p["sz"]*.70711) if p["corner"] else (p["sx"],0)
    half=Polygon([(bx-oz*.2-ox*.008,bz+ox*.2-oz*.008),(bx+oz*.2-ox*.008,bz-ox*.2-oz*.008),(bx+oz*.2+ox*.3,bz-ox*.2+oz*.3),(bx-oz*.2+ox*.3,bz+ox*.2+oz*.3)])
    hole=Point(dx,dz).buffer(dr,quad_segs=24).union(Point(bx,bz).buffer(br+.006,quad_segs=24).intersection(half)).convex_hull
    bed=bed.difference(hole); p["hole"]=hole
plate("Bed",bed,0,.030,.010,"cloth",6,(.2,.2))
if not GAME: cube("HeadLine",(0,.0002,g["head"]),(g["w"]/2,.0002,.0012),"line",0)
if not GAME and KIND=="snooker":
    hd,dr=g["head"],.292; n=96; grid("D",[[(r*math.cos(PI*i/n),.0002,hd+r*math.sin(PI*i/n)) for i in range(n+1)] for r in(dr-.0012,dr+.0012)],[[(0,0)]*(n+1)]*2,"line",0,(0,1,0))
elif not GAME: tube("FootSpot",[(0,0,g["foot"]),(0,.0004,g["foot"])],.006,"line",24)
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
