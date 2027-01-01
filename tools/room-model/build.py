# build.py <here>: the arena as a light model, without its light -> out/arena.blend. export.py lights it and packs it for the game.
# Game axes: x, y up from the slate, z along the table. The stage is as high as the floor the tables stand on.
import bpy, bmesh, math, random, sys
from mathutils import Vector, Matrix
HERE=sys.argv[1]; PI=math.pi
bpy.ops.wm.read_factory_settings(use_empty=True); sc=bpy.context.scene
STAGE=.055; FL=-.8-STAGE; W,L,H=7.5,9.0,4.6; random.seed(11); M={}
def mat(n,col=(0,0,0),glow=None,power=1.0): # All matt: the game shows the light as it was saved
    m=bpy.data.materials.new("A_"+n); m.use_nodes=True; i=m.node_tree.nodes["Principled BSDF"].inputs; i["Base Color"].default_value=(*col,1); i["Roughness"].default_value=1; i["Specular IOR Level"].default_value=0
    if glow: i["Emission Color"].default_value=(*glow,1); i["Emission Strength"].default_value=power
    M[n]=m
for n,c in dict(floor=(.012,.012,.0135),rug=(.0165,.0162,.016),alu=(.17,.175,.185),steel=(.045,.045,.049),dark=(.012,.012,.013),gloss=(.011,.011,.0125),wall=(.014,.014,.015),panel=(.034,.034,.037),
    drape=(.030,.030,.033),step=(.016,.016,.017),seat=(.016,.016,.017),hide=(.020,.018,.017),folk0=(.007,.007,.008),folk1=(.014,.014,.016),folk2=(.030,.029,.028),folk3=(.010,.011,.015),folk4=(.016,.0115,.0105),
    locks=(.007,.006,.0055),locks2=(.012,.009,.007),face=(.026,.019,.0155),white=(.55,.55,.55),towel=(.68,.68,.67),water=(.16,.19,.21),gold=(.46,.28,.085),maple=(.50,.33,.17)).items(): mat(n,c)
for n,c,p in(("blueline",(.012,.10,1.0),1.5),("dimline",(1,.93,.84),1.6),("lens",(1,.96,.90),2.0),("red",(1,.03,.02),4),("monitor",(.35,.42,.55),.35),("warmline",(1,.75,.42),1.2),("_score",(.30,.33,.38),.30)): mat(n,(0,0,0),c,p)
# ---------------------------------------------------------------- helpers
G=lambda x,y,z:(x,-z,y)
def obj(name,v,f,m,smooth=40):
    me=bpy.data.meshes.new(name); me.from_pydata([G(*p) for p in v],[],f); me.materials.append(M[m]); me.validate(); o=bpy.data.objects.new(name,me); sc.collection.objects.link(o)
    bm=bmesh.new(); bm.from_mesh(me); bmesh.ops.remove_doubles(bm,verts=bm.verts,dist=2e-6); bmesh.ops.recalc_face_normals(bm,faces=bm.faces); bm.to_mesh(me); bm.free()
    if smooth:
        for p in me.polygons: p.use_smooth=True
        me.set_sharp_from_angle(angle=math.radians(smooth))
    return o
def grid(name,rows,m,smooth=40,face=None):
    R,C=len(rows),len(rows[0]); o=obj(name,[p for r in rows for p in r],[(r*C+c,r*C+c+1,(r+1)*C+c+1,(r+1)*C+c) for r in range(R-1) for c in range(C-1)],m,smooth)
    if face is not None and sum(p.normal.dot(Vector(G(*face)))*p.area for p in o.data.polygons)<0: o.data.flip_normals()
    return o
def apply(o):
    me=bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get())); o.modifiers.clear(); o.data=me
def tube(name,pts,r,m,n=8,cap=True):
    pts=[Vector(p) for p in pts]; rows=[]; rs=r if isinstance(r,(list,tuple)) else [r]*len(pts); n=min(n,5 if max(rs)<.02 else 8 if max(rs)<.05 else 14); a=(pts[1]-pts[0]).normalized().orthogonal().normalized()
    for i,p in enumerate(pts):
        t=(pts[min(i+1,len(pts)-1)]-pts[max(i-1,0)]).normalized(); a=(a-t*a.dot(t)).normalized(); b=t.cross(a); rows.append([tuple(p+(a*math.cos(2*PI*k/n)+b*math.sin(2*PI*k/n))*rs[i]) for k in range(n+1)])
    if cap: rows=[[tuple(pts[0])]*(n+1)]+rows+[[tuple(pts[-1])]*(n+1)]
    return grid(name,rows,m,50)
def cube(name,c,h,m,bev=0,yaw=0):
    o=obj(name,[(c[0]+x*h[0],c[1]+y*h[1],c[2]+z*h[2]) for x in(-1,1) for y in(-1,1) for z in(-1,1)],[(0,1,3,2),(4,6,7,5),(0,4,5,1),(2,3,7,6),(0,2,6,4),(1,5,7,3)],m,0)
    if bev>=.012: k=o.modifiers.new("b","BEVEL"); k.width=bev; k.segments=1; apply(o)
    return o
def outline(hx,hz,r,n=20): return [(sx*(hx-r)+r*math.cos(a0+PI/2*i/n),sz*(hz-r)+r*math.sin(a0+PI/2*i/n)) for sx,sz,a0 in((1,1,0),(-1,1,PI/2),(-1,-1,PI),(1,-1,1.5*PI)) for i in range(n+1)]
def fewer(o,n): # About n triangles
    o.data.calc_loop_triangles(); t=len(o.data.loop_triangles)
    if t>n: k=o.modifiers.new("d","DECIMATE"); k.ratio=n/t; k.use_collapse_triangulate=True; apply(o)
    for p in o.data.polygons: p.use_smooth=True
    return o
F=lambda y:FL+y
def box_(n,x0,x1,y0,y1,z0,z1,m,bv=.004): return cube(n,((x0+x1)/2,F((y0+y1)/2),(z0+z1)/2),(abs(x1-x0)/2,abs(y1-y0)/2,abs(z1-z0)/2),m,bv)
def lathe(n,x,y,z,prof,m,k=32,smooth=35):
    k=min(k,10 if max(r for r,_ in prof)<.06 else 18 if max(r for r,_ in prof)<.16 else 26)
    rows=[[(x+r*math.cos(2*PI*i/k),F(y+h),z+r*math.sin(2*PI*i/k)) for i in range(k+1)] for r,h in prof]; return grid(n,rows,m,smooth)
def sheet(n,p,m): return obj(n,p,[(0,1,2,3)],m,0)
def soft(n,c,h,m,r=.05,yaw=0,seg=2): # an upholstered block
    o=cube(n,(0,0,0),h,m,0); k=o.modifiers.new("b","BEVEL"); k.width=min(r,min(h)*.95); k.segments=seg; apply(o)
    for p in o.data.polygons: p.use_smooth=True
    o.data.set_sharp_from_angle(angle=math.radians(60)); o.location=G(c[0],F(c[1]),c[2]); o.rotation_euler=(0,0,yaw); return o
# ------------------------------------------------------------------------------------------------ floor and stage
sheet("Ground",[(-W,FL,L),(W,FL,L),(W,FL,-L),(-W,FL,-L)],"floor")
sheet("Rug",[(-2.45,F(STAGE),3.35),(2.45,F(STAGE),3.35),(2.45,F(STAGE),-3.35),(-2.45,F(STAGE),-3.35)],"rug")
for s in(-1,1):
    box_("Edge",s*2.45,s*2.500,0,.056,-3.40,3.40,"steel",0); box_("Edge",-2.45,2.45,0,.056,s*3.35,s*3.400,"steel",0)
    box_("Line",s*2.501,s*2.506,.016,.034,-3.40,3.40,"blueline",0); box_("Line",-2.50,2.50,.016,.034,s*3.401,s*3.406,"blueline",0)
box_("Roof",-W,W,H,H+.05,-L,L,"wall",0)
# ------------------------------------------------------------------------------------------------ the two ends: a screen made of cabinets, a low step with the cup
for s in(-1,1):
    box_("End",-W,W,0,H,s*L,s*(L+.05),"wall",0); z=s*(L-.52); d=1 if s<0 else -1
    n=464; rows=[[(-W+2*W*i/n,F(y),s*(L-.16-.055*math.sin(i*2*PI/n*58+1.1*math.sin(i*.021))-.018*math.sin(i*.23)*(1.2-y/H))) for i in range(n+1)] for y in(.02,.3,.7,1.3,2.1,3.1,H)]
    grid("Drape",rows,"drape",60,(0,0,-s))
    x0,y0,y1=3.1,1.58,3.52; p=lambda a,y:(a*d,F(y),z); sheet("_Screen",[p(-x0,y0),p(x0,y0),p(x0,y1),p(-x0,y1)],"_score")
    box_("Back",-x0-.04,x0+.04,y0-.04,y1+.04,z+s*.004,z+s*.10,"dark",.01)
    for a in(-x0-.05,x0): box_("Bezel",a,a+.05,y0-.05,y1+.05,z+s*.05,z-s*.018,"gloss",.005)
    for y in(y0-.05,y1): box_("Bezel",-x0,x0,y,y+.05,z+s*.05,z-s*.018,"gloss",.005)
    for a in(-2.1,2.1): box_("Post",a-.04,a+.04,.16,y0,z+s*.03,z+s*.10,"steel",.005); box_("Post",a-.25,a+.25,.16,.18,z-s*.25,z+s*.25,"steel",.005)
    box_("Plinth",-4.2,4.2,0,.16,s*(L-.35),s*(L-1.75),"gloss",.012)
cup=-L+1.15
box_("Stand",-.24,.24,.16,1.02,cup-.24,cup+.24,"gloss",.012); box_("Stand",-.27,.27,1.02,1.05,cup-.27,cup+.27,"gold",.006); box_("Line",-.245,.245,.165,.172,cup+.242,cup+.246,"warmline",0)
lathe("Cup",0,1.05,cup,[(0,0),(.135,0),(.140,.012),(.110,.062),(.060,.085),(.036,.130),(.030,.165),(.052,.186),(.032,.205),(.060,.230),(.120,.280),(.165,.350),(.185,.430),(.190,.500),(.208,.526),(.180,.500),(.0,.26)],"gold",26)
for a in(-1,1): tube("Ear",[(a*(.150+.115*math.sin(PI*t/8)+.03*t/8),F(1.05+.315+.170*t/8+.035*math.sin(2*PI*t/8)),cup) for t in range(9)],[.011+.004*math.sin(PI*t/8) for t in range(9)],"gold",5)
# ------------------------------------------------------------------------------------------------ the stands
ROW,RISE,BASE=.68,.38,.26; FRONT=W-2.86
def chair_mesh(): # A folding seat of a hall
    a=[soft("x",(0,.45,.02),(.225,.045,.215),"seat",.035,0,1),soft("x",(0,.76,-.235),(.225,.235,.040),"seat",.035,0,1)]
    a+=[box_("x",-.20,.20,.06,.40,-.215,-.19,"dark",.01)]
    for s in(-1,1): a+=[box_("x",s*.243-.016,s*.243+.016,0,.60,-.20,.16,"dark"),box_("x",s*.243-.026,s*.243+.026,.60,.63,-.22,.20,"step")]
    return join_(a,"HallSeat")
def join_(a,n):
    for o in a: o.data.transform(o.matrix_basis); o.matrix_basis=Matrix()
    with bpy.context.temp_override(active_object=a[0],selected_editable_objects=a,selected_objects=a,object=a[0]): bpy.ops.object.join()
    me=a[0].data; me.name=n; bpy.data.objects.remove(a[0]); return me
def put(me,x,y,z,yaw,mats=None,s=1):
    o=bpy.data.objects.new(me.name,me); sc.collection.objects.link(o); o.location=G(x,F(y),z); o.rotation_euler=(0,0,yaw); o.scale=(s,s,s)
    if mats:
        for i,m in enumerate(mats): o.material_slots[i].link="OBJECT"; o.material_slots[i].material=m
    return o
def blob(n,parts,m,many,vox=.014): # parts grown together, smooth like cloth
    a=[]
    for kind,*q in parts:
        if kind=="e": c,r=q; bpy.ops.mesh.primitive_uv_sphere_add(segments=16,ring_count=10,radius=1); o=bpy.context.object; o.data.transform(Matrix.Diagonal((r[0],r[2],r[1],1))); o.data.transform(Matrix.Translation(G(*c))); a.append(o)
        else: a.append(tube("x",q[0],q[1],m,14))
    with bpy.context.temp_override(active_object=a[0],selected_editable_objects=a,selected_objects=a,object=a[0]): bpy.ops.object.join()
    o=a[0]; o.data.materials.clear(); o.data.materials.append(M[m])
    for p in o.data.polygons: p.material_index=0
    k=o.modifiers.new("r","REMESH"); k.mode="VOXEL"; k.voxel_size=vox; k=o.modifiers.new("s","SMOOTH"); k.factor=.5; k.iterations=2 if vox<.012 else 5; apply(o)
    return fewer(o,many)
for n in("top","legs","skin","hair","shoe"): mat(n)
def person(pose,lean,hairy): # seated, looking along +z, its seat .45 high; no face
    R=random.uniform; sh=.99; hipz=-.09; cz=hipz+lean*.45; w=R(.170,.196); belly=R(.0,.03)
    top=[("t",[(0,.50,hipz),(0,.62,hipz+.01+lean*.10),(0,.80,cz-.01+lean*.02),(0,.93,cz),(0,1.02,cz+.005)],[.134+belly,.138+belly,.148+belly*.5,.136,.066])]+[("e",(s*(w-.035),.945,cz),(.066,.064,.076)) for s in(-1,1)]+[("e",(0,.84,cz+.01),(w-.005,.16,.130)),("e",(0,.985,cz-.005),(.145,.060,.085))]+[("t",[(0,1.00,cz),(0,1.055,cz+.006)],[.088,.082])]
    H={"lap":((.15,.56,.30),(.06,.585,.36)),"clap":((.20,.70,.20),(.025,.86,.33)),"fold":((.235,.70,.10),(-.07,.765,.185)),"chin":((.19,.66,.27),(.045,1.045,cz+.145)),"rest":((.245,.66,.06),(.235,.645,.30))}[pose]
    hands=[]
    for s in(-1,1):
        e,h=H; 
        if pose=="chin" and s>0: e,h=((.17,.60,.22),(-.02,.66,.24))
        a=Vector((s*(w-.01),.945,cz)); e=Vector((s*e[0],e[1],e[2])); h=Vector((s*h[0],h[1]+(.012 if s>0 else 0),h[2]+(.02 if s>0 and pose=="fold" else 0)))
        top.append(("t",[a,a.lerp(e,.5)+Vector((s*.012,0,-.01)),e,e.lerp(h,.5),e.lerp(h,.88)],[.062,.059,.053,.046,.037])); hands+=[("e",tuple(h),(.036,.030,.048)),("t",[e.lerp(h,.80),h],[.026,.026])]
    legs=[("e",(0,.53,hipz),(.165,.095,.135))]; shoes=[]
    for s in(-1,1):
        k=Vector((s*R(.10,.15),.545,.33)); f=Vector((s*R(.10,.16),.09,R(.25,.38))); legs.append(("t",[(s*.085,.525,hipz+.02),(s*.10,.54,.14),k,k.lerp(f,.15)+Vector((0,0,.012)),k.lerp(f,.6),f],[.088,.080,.060,.058,.050,.043])); shoes+=[("e",(f.x,.045,f.z+.055),(.046,.045,.125))]
    hy,hz=1.178,cz+.035+lean*.08
    skin=[("e",(0,hy,hz),(.079,.104,.098)),("e",(0,hy-.055,hz+.022),(.055,.055,.062)),("t",[(0,.99,cz),(0,hy-.05,hz-.012)],[.062,.058]),("e",(0,hy-.018,hz+.088),(.012,.020,.016))]+[("e",(s*.074,hy-.008,hz-.008),(.010,.026,.017)) for s in(-1,1)]+hands
    hair={0:[("e",(0,hy+.038,hz-.030),(.093,.092,.107)),("e",(0,hy+.082,hz+.036),(.066,.028,.052))], # short, with a parting
        1:[("e",(0,hy+.034,hz-.034),(.101,.102,.112)),("e",(0,hy-.095,hz-.058),(.100,.135,.056)),("e",(.070,hy-.080,hz+.005),(.030,.110,.045)),("e",(-.070,hy-.080,hz+.005),(.030,.110,.045))], # long
        2:[("e",(0,hy+.038,hz-.029),(.092,.092,.106)),("e",(0,hy+.090,hz-.085),(.046,.046,.046))], # a bun
        3:[("e",(0,hy+.042,hz-.012),(.094,.080,.106)),("e",(0,hy+.034,hz+.090),(.064,.010,.062))]}[hairy] # a cap
    a=[blob("x",top,"top",240),blob("x",legs,"legs",70),blob("x",skin,"skin",130,.009),blob("x",hair,"hair",90,.010),blob("x",shoes,"shoe",16)]
    return join_(a,f"Person_{pose}_{hairy}")
folk=[person(p,l,h) for p,l,h in(("lap",.10,0),("fold",.0,0),("clap",.06,1),("rest",-.02,0),("chin",.20,0),("lap",.02,1),("fold",.08,2),("rest",.0,3),("clap",.0,0),("lap",.22,0),("chin",.16,1),("rest",.03,2))]
print("people",[len(m.polygons) for m in folk]); hs=chair_mesh(); filled=0
AISLE=(-3.55,3.55)
for s in(-1,1):
    X=lambda off:s*(FRONT+off)
    # front: a black wall with the ribbon of light let into it, a rail above
    box_("Front",X(0),X(.10),0,.90,-7.45,7.45,"gloss",.012); k=2*7.35/1.45
    for i in range(10): z=-6.6+1.467*i; box_("Inset",X(-.012),X(.01),.14,.76,z-.66,z+.66,"panel",.006)
    for y in(1.02,): tube("Rail",[(X(.05),F(y),-7.4),(X(.05),F(y),7.4)],.019,"alu",16)
    for i in range(11): z=-7.3+1.46*i; tube("Post",[(X(.05),F(.90),z),(X(.05),F(1.02),z)],.012,"alu",10)
    for r in range(4):
        y=BASE+RISE*r; a=.10+ROW*r; box_("Tier",X(a),s*W,y-.38,y,-7.45,7.45,"step",.008); box_("Nose",X(a-.002),X(a+.03),y-.012,y+.003,-7.45,7.45,"steel",.002)
        for z0,z1 in((-7.4,-4.1),(-3.0,3.0),(4.1,7.4)):
            n=int((z1-z0)/.545); pad=((z1-z0)-n*.545)/2
            for i in range(n):
                z=z0+pad+.545*(i+.5); yaw=PI/2*(-s); x=X(a+.40); put(hs,x,y,z,yaw)
                if random.random()<.86:
                    filled+=1; put(random.choice(folk),x,y+.02,z+random.uniform(-.02,.02),yaw+random.uniform(-.16,.16),[M["folk%d"%random.choice((0,0,1,1,1,2,3,3,4))],M["folk%d"%random.randrange(2)],M["face"],M[random.choice(("locks","locks","locks2"))],M["folk0"]],random.uniform(.95,1.05))
        if r: 
            for c in AISLE: # steps and the lights in them
                box_("Stair",X(a-.30),X(a),y-.38,y-RISE/2,c-.50,c+.50,"step",.006); box_("Line",X(a-.303),X(a-.306),y-RISE/2-.030,y-RISE/2-.024,c-.40,c+.40,"dimline",0)
    # the wall behind: padded panels with lines of light between every third
    for i in range(18):
        z=-8.5+i; box_("Pad",s*W,s*(W-.07),2.15,4.35,z-.485,z+.485,"panel",.03)
    box_("Side",s*W,s*(W+.05),0,H,-L,L,"wall",0)
print("seated",filled)
# ------------------------------------------------------------------------------------------------ rig: box trusses, heads and their light
def truss(a,b,y,h=.15):
    a,b=Vector(a),Vector(b); d=(b-a).normalized(); n=Vector((-d.z,0,d.x)); up=Vector((0,1,0)); P=lambda t,i,j:a+(b-a)*t+n*h*i+up*(F(y)+h*j); l=(b-a).length; k=int(l/.30)
    for i in(-1,1):
        for j in(-1,1): tube("Truss",[P(0,i,j),P(1,i,j)],.022,"alu",12)
    for q in range(k):
        t0,t1=q/k,(q+1)/k
        for i in(-1,1): tube("Brace",[P(t0,i,-1 if q%2 else 1),P(t1,i,1 if q%2 else -1)],.009,"alu",6,False)
        for j in(-1,1): tube("Brace",[P(t0,-1 if q%2 else 1,j),P(t1,1 if q%2 else -1,j)],.009,"alu",6,False)
TR=4.02
for x in(-3.1,3.1): truss((x,0,-8.6),(x,0,8.6),TR)
for z in(-5.2,5.2): truss((-3.1,0,z),(3.1,0,z),TR)
heads=[]
def head(x,z,at):
    y=TR-.33; box_("Clamp",x-.05,x+.05,y+.10,y+.20,z-.05,z+.05,"dark",.01); lathe("Base",x,y+.02,z,[(0,0),(.10,0),(.115,.02),(.115,.07),(.09,.09),(0,.09)],"dark",28)
    d=(Vector(at)-Vector((x,F(y-.12),z))).normalized(); c=Vector((x,F(y-.12),z)); side=d.cross(Vector((0,1,0))).normalized()
    for s in(-1,1): tube("Yoke",[c+side*s*.125+Vector((0,.15,0)),c+side*s*.130,c+side*s*.10],[.022,.024,.030],"dark",10)
    tube("Head",[c-d*.14,c-d*.12,c,c+d*.10,c+d*.17,c+d*.172],[.050,.085,.100,.096,.100,.090],"dark",28); o=tube("Lens",[c+d*.168,c+d*.174],[.084,.084],"lens",28); heads.append((c+d*.18,d))
for i in range(-4,5):
    for s in(-1,1): z=1.9*i+(.0 if abs(1.9*i)>.3 else 0); head(s*3.1,z,(s*1.1,FL,z*.55))
for x in(-1.9,-.65,.65,1.9): head(x,-5.2,(x*.7,F(2.2),-L)); head(x,5.2,(x*.7,F(2.2),L))
# ------------------------------------------------------------------------------------------------ the players' side
def armchair(x,z,yaw):
    a=[soft("x",(0,.375,.03),(.275,.085,.285),"hide",.05),soft("x",(0,.235,.0),(.30,.065,.33),"hide",.03)]; b=soft("x",(0,0,0),(.285,.255,.075),"hide",.06); b.location=G(0,F(.66),-.27); b.rotation_euler=(-.16,0,0); a.append(b)
    for s in(-1,1): a.append(soft("x",(s*.345,.375,.01),(.065,.205,.345),"hide",.055)); 
    for s in(-1,1):
        a.append(tube("x",[(s*.33,F(.0),.30),(s*.33,F(.012),.31),(s*.33,F(.012),-.31),(s*.33,F(.0),-.30)],.012,"alu",10))
        for q in(-.27,.27): a.append(tube("x",[(s*.33,F(.012),q),(s*.30,F(.18),q)],.012,"alu",10))
    for o in a: o.data.transform(Matrix.Translation((0,0,0)))
    me=join_(a,"Armchair"); me.transform(Matrix.Translation((0,0,-FL))); put(me,x,0,z,yaw)
def side_table(x,z):
    lathe("Foot",x,0,z,[(0,0),(.17,0),(.175,.008),(.165,.016),(.03,.024),(.018,.04),(.018,.52),(.06,.535)],"alu",40); lathe("Top",x,.535,z,[(0,0),(.255,0),(.265,.006),(.265,.016),(.258,.022),(0,.022)],"white",56); t=.557
    lathe("Glass",x-.07,t,z-.05,[(0,.004),(.029,.004),(.034,.118),(.037,.118),(.031,0),(0,0)],"water",32); lathe("Water",x-.07,t+.006,z-.05,[(0,0),(.0275,0),(.0315,.078),(0,.078)],"water",32)
    lathe("Bottle",x+.07,t,z+.05,[(0,0),(.030,0),(.033,.006),(.033,.135),(.028,.155),(.014,.180),(.013,.200),(0,.200)],"water",32); lathe("Cap",x+.07,t+.193,z+.05,[(0,0),(.0155,0),(.0155,.018),(.014,.020),(0,.020)],"white",24); lathe("Label",x+.07,t+.055,z+.05,[(.0335,0),(.0335,.05)],"hide",32)
    soft("Towel",(x+.10,t+.014,z-.10),(.075,.014,.055),"towel",.012,.4)
    for i,c in enumerate(((-.02,.12),(.02,.15))): cube("Chalk",(x+c[0],F(t+.011),z+c[1]),(.011,.011,.011),"hide",.002)
def cue_stand(x,z):
    lathe("CueFoot",x,0,z,[(0,0),(.15,0),(.155,.010),(.145,.020),(.02,.026),(0,.026)],"dark",40); tube("CuePost",[(x,F(.02),z),(x,F(.98),z)],.011,"steel",14); lathe("CueTop",x,.96,z,[(0,0),(.075,0),(.078,.008),(.075,.016),(0,.016)],"dark",36)
    for a in(-1,1):
        p=Vector((x,0,z+a*.062)); P=lambda y:tuple(p+Vector((0,F(y),0)))
        tube("Cue",[P(.028),P(.05),P(.34)],[.0155,.0150,.0140],"gloss",20); tube("Cue",[P(.34),P(.62),P(.72)],[.0141,.0120,.0110],"hide" if a>0 else "steel",20); tube("Cue",[P(.72),P(.735)],.0112,"gold",20); tube("Cue",[P(.735),P(1.43)],[.0108,.0064],"maple",20); tube("Cue",[P(1.43),P(1.452)],.0063,"white",16)
for s in(-1,1): armchair(-3.95,.95*s,PI/2); side_table(-3.95,1.78*s); cue_stand(-4.05,2.38*s)
# ------------------------------------------------------------------------------------------------ the scorer's desk
DX=3.95
box_("Desk",DX-.33,DX+.30,.06,.76,-1.20,1.20,"gloss",.015); box_("Desk",DX-.29,DX+.27,0,.06,-1.15,1.15,"dark",.005); box_("DeskTop",DX-.40,DX+.36,.76,.80,-1.28,1.28,"steel",.012)
box_("Inset",DX-.338,DX-.330,.15,.66,-1.12,1.12,"panel",.006)
for z in(-.55,.55):
    box_("Monitor",DX-.02,DX+.005,.93,1.24,z-.27,z+.27,"dark",.010); sheet("Shown",[(DX+.0065,F(.945),z+.255),(DX+.0065,F(.945),z-.255),(DX+.0065,F(1.225),z-.255),(DX+.0065,F(1.225),z+.255)],"monitor"); tube("Neck",[(DX-.01,F(.81),z),(DX-.02,F(.96),z)],.016,"alu",12); lathe("Foot",DX-.01,.80,z,[(0,0),(.10,0),(.10,.008),(0,.012)],"gloss",32)
    put(hs,DX+.68,.04,z,-PI/2)
    tube("Mic",[(DX+.20,F(.80),z+.33),(DX+.21,F(.95),z+.33),(DX+.27,F(1.05),z+.31)],[.005,.004,.004],"dark",8); lathe("MicBase",DX+.20,.80,z+.33,[(0,0),(.045,0),(.045,.02),(0,.022)],"dark",24)
# ------------------------------------------------------------------------------------------------ television cameras
def telecamera(x,z):
    yaw=math.atan2(-x,-z); R=Matrix.Rotation(yaw,4,"Z"); a=[]
    for i in range(3):
        t=2.0944*i+.5; f=Vector((.48*math.sin(t),F(.03),.48*math.cos(t))); k=Vector((.05*math.sin(t),F(1.05),.05*math.cos(t))); a+=[tube("x",[f,f.lerp(k,.52)],.016,"dark",10),tube("x",[f.lerp(k,.45),k],.022,"steel",10),lathe("x",f.x,0,f.z,[(0,0),(.035,0),(.035,.02),(.02,.035),(0,.035)],"dark",16)]
        a.append(tube("x",[f.lerp(k,.35),(0,F(.44),0)],.008,"steel",8))
    a+=[lathe("x",0,1.03,0,[(0,0),(.075,0),(.08,.03),(.06,.07),(.06,.12),(0,.12)],"dark",28),box_("x",-.09,.09,1.15,1.19,-.20,.16,"steel",.01),box_("x",-.085,.085,1.19,1.43,-.27,.13,"dark",.022),box_("x",-.088,.088,1.25,1.30,-.20,.06,"hide",.006),box_("x",-.07,.07,1.22,1.40,-.42,-.27,"dark",.015)]
    a+=[tube("x",[(0,F(1.31),.12),(0,F(1.31),.20),(0,F(1.31),.21),(0,F(1.31),.40)],[.060,.060,.078,.078],"dark",32),box_("x",-.105,.105,1.235,1.385,.38,.50,"dark",.012),tube("x",[(0,F(1.31),.500),(0,F(1.31),.503)],[.062,.060],"gloss",32)]
    a+=[tube("x",[(0,F(1.43),-.16),(0,F(1.50),-.14),(0,F(1.50),.04),(0,F(1.43),.06)],.012,"dark",10),box_("x",-.10,.10,1.47,1.61,-.34,-.24,"dark",.012),box_("x",-.012,.012,1.505,1.53,.055,.075,"red",.002)]
    for s in(-1,1): a.append(tube("x",[(s*.08,F(1.17),-.15),(s*.17,F(1.10),-.45),(s*.17,F(1.08),-.62)],[.010,.010,.016],"dark",10))
    me=join_(a,"Telecamera"); me.transform(Matrix.Translation((0,0,-FL))); put(me,x,0,z,yaw)
for x in(-3.7,3.7):
    for z in(-5.7,5.7): telecamera(x,z)
# ------------------------------------------------------------------------------------------------ points between the ends of long pieces, to hold the light
STEP=dict(Ground=.30,Rug=.075,End=.7,Roof=1.2,Side=.7,Pad=.36,Tier=.6,Front=.6,Inset=.45,Nose=1.3,Edge=.5,Line=3,Rail=1.5,Plinth=.4,Back=.7,Bezel=.8,Desk=.35,DeskTop=.4,Stand=.25,Truss=1.4,Stair=.5)
for o in list(sc.objects):
    n=o.name.split(".")[0]
    if n not in STEP: continue
    bm=bmesh.new(); bm.from_mesh(o.data)
    if n in("Ground","Rug"): # squares
        hx,hz=(W,L) if n=="Ground" else (2.45,3.35)
        for a,h in((0,hx),(1,hz)):
            k=math.ceil(2*h/STEP[n])
            for i in range(1,k): at=[0,0,0]; at[a]=-h+2*h*i/k; no=[0,0,0]; no[a]=1; bmesh.ops.bisect_plane(bm,geom=bm.verts[:]+bm.edges[:]+bm.faces[:],plane_co=at,plane_no=no)
    while e:=[x for x in bm.edges if x.calc_length()>STEP[n]*1.01]: bmesh.ops.subdivide_edges(bm,edges=e,cuts=1)
    bmesh.ops.triangulate(bm,faces=bm.faces[:]); bm.to_mesh(o.data); bm.free()
bpy.ops.wm.save_as_mainfile(filepath=HERE+"/out/arena.blend")
import collections; c=collections.Counter()
for o in sc.objects: o.data.calc_loop_triangles(); c[o.name.split(".")[0]]+=len(o.data.loop_triangles)
print("TRIANGLES",sum(c.values()),"OBJECTS",len(sc.objects)); print(c.most_common(24))

