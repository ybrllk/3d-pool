# ---------------------------------------------------------------- flat dark rails with a metal edge, metal corners
FLOOR=(0,0); RODS=None; TR=.014 # Its balls stay inside
outer=Polygon([(p[0],p[1]) for p in outline(HX,HZ,RND)]); inner=Polygon([(p[0],p[1]) for p in outline(HX-TR,HZ-TR,RND-TR)])
LINER=.0115
hole=None
for P in pockets:
    c=dense(P["cut"]); bx,bz,br=P["back"]; a,b=c[0],c[-1]; ox,oz=(P["sx"]*.70711,P["sz"]*.70711) if P["corner"] else (P["sx"],0)
    P["cutpoly"]=Polygon(c+[(b[0]-ox*.2,b[1]-oz*.2),(a[0]-ox*.2,a[1]-oz*.2)]).buffer(0); h=P["cutpoly"].buffer(LINER,quad_segs=16); hole=h if hole is None else hole.union(h)
frame_=outer.difference(box(-CX-.0008,-CZ-.0008,CX+.0008,CZ+.0008)).difference(hole)
J=.0007; EZ,EX=CZ-.110,CX-.110 # Where the metal corner meets the dark rail
corner=None
for sx in(-1,1):
    for sz in(-1,1):
        a,c=sorted((sx*EX,sx*2)),sorted((sz*EZ,sz*3)); q=box(a[0],c[0],a[1],c[1]); corner=q if corner is None else corner.union(q)
rail=frame_.intersection(inner).difference(corner.buffer(J,join_style=2)); metal=frame_.intersection(corner)
for pg in rail.geoms:
    x0,z0,x1,z1=pg.bounds; plate("Rail",pg,TOP,.034,.0016,"charcoal",3,(.25,.25))
for pg in metal.geoms: plate("Corner",pg,TOP+.0008,.036,.0050,"alu",6,(.5,.5))
trim=outer.difference(inner.buffer(J,join_style=1)).difference(corner.buffer(J,join_style=2))
for pg in trim.geoms:
    x0,z0,x1,z1=pg.bounds; plate("Trim",pg,TOP+.0008,.036,.0042,"alu",5,(.5,.5),"z" if z1-z0>x1-x0 else None)
ring("Groove",[(-.040,.0155),(-.010,.0155),(-.010,.0070),(-.004,.0070)],"under")
def diamond(x,z,rot):
    a,b=.0115,.0062; a,b=(b,a) if rot else (a,b); plate("Diamond",Polygon([(x-a,z),(x,z-b),(x+a,z),(x,z+b)]),TOP+.0004,.004,.0003,"pearl",2)
for sx in(-1,1):
    for k in(-3,-2,-1,1,2,3): diamond(sx*(CX+.052),k*g["l"]/8,True)
for sz in(-1,1):
    for k in(-1,0,1): diamond(k*g["w"]/4,sz*(CZ+.052),False)
# ---------------------------------------------------------------- rubber round the pockets
for P in pockets:
    line=[q for q in dense(P["cut"]) if max(abs(q[0])-CX,abs(q[1])-CZ)>=-.004]; bx,bz,br=P["back"]
    n=len(line); nr=[]
    for i in range(n):
        a,b=line[max(0,i-3)],line[min(n-1,i+3)]; t=Vector((b[0]-a[0],b[1]-a[1])).normalized(); q=Vector((-t.y,t.x))
        if q.dot(Vector((line[i][0]-bx,line[i][1]-bz)))<0: q=-q
        nr.append(q)
    W=LINER-.0004; prof=[(0,-.062),(0,-.030),(0,.0),(0,.030),(0,TOP-.0080),(.0006,TOP-.0040),(.0022,TOP-.0004),(.0046,TOP+.0018),(.0070,TOP+.0024),(.0092,TOP+.0018),(.0106,TOP+.0004),(W,TOP-.0030),(W,TOP-.0200)]
    prof=[(-.0012+d*(1.0+.0012/W),y) for d,y in prof]
    rows=[[(p[0]+q.x*d,y,p[1]+q.y*d) for p,q in zip(line,nr)] for d,y in prof]; L=[0]
    for a,b in zip(line,line[1:]): L.append(L[-1]+math.hypot(a[0]-b[0],a[1]-b[1]))
    grid("PocketRubber",rows,[[(l/.12,j*.05) for l in L] for j in range(len(prof))],"rubber",50,(0,1,0))
# ---------------------------------------------------------------- body: black satin, one bright line that steps down to the corners
body=[(-.0100,.0072),(-.0060,.0066),(-.0040,.0046),(-.0040,-.0600),(-.0052,-.1000),(-.0090,-.1350),(-.0160,-.1650),(-.0290,-.1850),(-.0500,-.1960),(-.0800,-.2000),(-.1900,-.2000)]
ring("Body",body,"satin",smooth=60)
def face(y):
    for (d0,a),(d1,b) in zip(body,body[1:]):
        if b<=y<=a: return d0+(d1-d0)*(a-y)/max(1e-9,a-b)
    return body[-1][0]
o=outline(HX,HZ,RND,24); o.append(o[0]); pts=[]
for (ax,az,anx,anz),(bx_,bz_,bnx,bnz) in zip(o,o[1:]):
    l=math.hypot(ax-bx_,az-bz_); k=max(1,int(l/.012)); pts+=[(ax+(bx_-ax)*i/k,az+(bz_-az)*i/k,*(Vector((anx,anz)).lerp(Vector((bnx,bnz)),i/k).normalized())) for i in range(k)]
pts.append(pts[0])
def lineY(x,z,nx,nz):
    e=(HZ-abs(z)) if abs(nx)>.99 else (HX-abs(x)) if abs(nz)>.99 else 0; b0,b1=(.50,.44) if abs(nx)>.99 else (.33,.27)
    return -.052-.068*max(0,min(1,(b0-e)/(b0-b1)))
rows=[];uvs=[]
for dy,dd in((.0032,-.002),(.0030,.0006),(.0022,.0014),(-.0022,.0014),(-.0030,.0006),(-.0032,-.002)):
    r=[]
    for x,z,nx,nz in pts: y=lineY(x,z,nx,nz)+dy; d=face(y)+dd; r.append((x+nx*d,y,z+nz*d))
    rows.append(r); uvs.append([(i*.024,dy*2) for i in range(len(pts))])
ob=grid("AccentLine",rows,uvs,"alu",40)
if sum(Vector((p.center.x,p.center.y,0)).normalized().dot(p.normal)*p.area for p in ob.data.polygons)<0: ob.data.flip_normals()
cube("Under",(0,-.17,0),(HX-.17,.026,HZ-.17),"under",0)
# ---------------------------------------------------------------- four slabs leaning out to the corners, on metal shoes, with beams
U=-.1995; TX,TZ=HX-.285,HZ-.450; FX,FZ=HX-.200,HZ-.255
def at(t): return (FX+(TX-FX)*t,FZ+(TZ-FZ)*t,.050+.036*t,.066+.096*t,FL+(U-FL)*t) # middle, half sizes, height
def loft(name,sx,sz,t0,t1,grow,m,bev):
    v=[]
    for t in(t0,t1):
        x,z,hx,hz,y=at(t)
        for q,w in((-1,-1),(1,-1),(1,1),(-1,1)): v.append((sx*x+q*(hx+grow),y,sz*z+w*(hz+grow)))
    ob=obj(name,v,[(0,1,2,3),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)],None,m,0); bevel(ob,bev,4); boxuv(ob,(.5,.5)); return ob
for sx in(-1,1):
    for sz in(-1,1):
        loft("Leg",sx,sz,.115,1,0,"satin",.007); loft("Shoe",sx,sz,.016,.118,.0035,"alu",.004); loft("Pad",sx,sz,0,.018,-.010,"rubber",.002)
        # a slim metal inlay up the outer face, along its front edge
        q=[]
        for t in(.14,.965):
            x,z,hx,hz,y=at(t)
            for w in(.70,.80): q.append((sx*(x+hx+.0006),y,sz*(z+hz*w)))
        ob=obj("Inlay",[q[0],q[1],q[3],q[2]],[(0,1,2,3)],None,"alu",0)
        if ob.data.polygons[0].normal.x*sx<0: ob.data.flip_normals()
        boxuv(ob,(.5,.5))
for s in(-1,1): cube("Beam",(0,-.245,s*TZ),(TX-.06,.046,.040),"satin",.006)
cube("BeamLong",(0,-.245,0),(.050,.046,TZ-.03),"satin",.006)
