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
ring("Crown",[(0,-.0780),(.016,-.0780),(.016,-.0830),(.011,-.0850),(.0085,-.0890),(.0035,-.0925),(0,-.0930)],"goldsatin",**ph)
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
# ---------------------------------------------------------------- white leather
LEA="leather"; LOW=(-.052,.040,.024,.8); FOLD=0; POINTS=(150,90); FLOOR=(-.0768,-.0768); RODS=("gold","gold","liner",.0040,.085)
for P in pockets: leather(P)
