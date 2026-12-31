# ---------------------------------------------------------------- rails of dark mahogany
LEA="tan"; FLOOR=(-.0990,-.0990); RODS=("iron","brass","tan",.0045,.140)
outer=Polygon([(p[0],p[1]) for p in outline(HX,HZ,RND)])
wood=outer.difference(box(-CX-.0008,-CZ-.0008,CX+.0008,CZ+.0008))
past_=lambda q:max(abs(q[0])-CX,abs(q[1])-CZ)>=-.001
cc=[q for p in pockets if p["corner"] for q in dense(p["cut"]) if past_(q)]; cm=[q for p in pockets if not p["corner"] for q in dense(p["cut"]) if past_(q)]
cz=min(CZ,min(abs(q[1]) for q in cc))-.010; cx=min(CX,min(abs(q[0]) for q in cc))-.010; sz_=max(abs(q[1]) for q in cm)+.014
print("LEATHER",cz,cx,sz_)
LAP=.009
wood=wood.difference(box(-2,-sz_+LAP,2,sz_-LAP))
for sx in(-1,1):
    for sz in(-1,1): a,c=sorted((sx*(cx+LAP),sx*2)),sorted((sz*(cz+LAP),sz*3)); wood=wood.difference(box(a[0],c[0],a[1],c[1]))
for pg in wood.geoms:
    x0,z0,x1,z1=pg.bounds; plate("Rail",pg,TOP,.034,.0125,"mahog",9,(1.2,.3),"z" if z1-z0>x1-x0 else None)
for P in pockets: leather(P)
# ---------------------------------------------------------------- below the rail: small steps, the gold band, a dark moulding
def bump(y0,y1,d0,d1,n=8): return [(d0+(d1-d0)*math.sin(PI*i/n),y0+(y1-y0)*i/n) for i in range(n+1)]
ring("Steps",[(-.040,.0165),(-.004,.0165)]+bump(.0160,.0080,-.0035,.0010)+[(-.0075,.0074),(-.0075,.0058)]+bump(.0054,-.0020,-.0065,-.0025)+[(-.0105,-.0026),(-.0105,-.0044)]+bump(-.0048,-.0100,-.0100,-.0070,6)+[(-.0130,-.0105)],"darkwood",uv=(1.2,.3))
ring("GoldBand",[(-.0130,-.0104),(-.0115,-.0112),(-.0102,-.0130)]+bump(-.0140,-.0660,-.0100,-.0084,12)+[(-.0104,-.0672),(-.0130,-.0680)],"goldpaint")
ring("Lower",[(-.0130,-.0678)]+bump(-.0684,-.0770,-.0105,-.0040)+[(-.0130,-.0776),(-.0130,-.0796)]+bump(-.0800,-.0880,-.0125,-.0080)+[(-.0190,-.0888),(-.0230,-.0940),(-.0330,-.0985),(-.0480,-.1000),(-.1800,-.1000)],"darkwood",uv=(1.2,.3))
cube("Under",(0,-.13,0),(HX-.20,.028,HZ-.20),"under",0)
# ---------------------------------------------------------------- frame and legs
LX,LZ=HX-.185,HZ-.205; BL=.076; PF=-.250; zs=[-LZ,-LZ*.34,LZ*.34,LZ]; FACE=.030
def rib(y): # long level grooves
    t=((y+.100)/.0165)%1; return -.0065*max(0,1-abs(t-.5)/.17)**.5 if abs(t-.5)<.17 else .0012*math.sin(PI*((t-.67)%1)/.66)
def board(at,q0,q1,out):
    "a grooved board between two legs; its foot steps up near them. at(q, d, y): d outwards"
    L=q1-q0; lo_=lambda u:(lambda e:-.160 if e<.075 else -.160-.022*(1-math.cos(PI*min(1,(e-.075)/.045)))/2 if e<.120 else -.190 if e<.134 else -.190-.040*math.sin(PI/2*min(1,(e-.134)/.085)))(min(u,L-u))
    cut=[0,.074,.0751,.085,.095,.105,.1199,.1201,.1339,.1341]+[.134+.085*i/10 for i in range(1,11)]; us=sorted(set([round(u,5) for u in cut]+[round(L-u,5) for u in cut]+[L*.5]))
    ys=[-.1002]+[-.099-.0165*i/10 for i in range(2,84,2)] # Its top lies under the shelf the pockets look down on
    rows=[];uvs=[]
    for y in ys: rows.append([at(q0+u,rib(max(y,lo_(u))) if y>lo_(u) else 0,max(y,lo_(u))) for u in us]); uvs.append([(u/1.2,y/.3) for u in us])
    for d,yy in((-.002,-.0020),(-.030,-.0020)): rows.append([at(q0+u,d,lo_(u)+yy) for u in us]); uvs.append([(u/1.2,.2) for u in us])
    grid("Board",rows,uvs,"goldpaint",30,out)
f=LX+.064; 
for s in(-1,1):
    for a,b in zip(zs,zs[1:]): board(lambda q,d,y:(s*(f+d),y,q),a+BL-.004,b-BL+.004,(s,0,0))
    board(lambda q,d,y:(q,y,s*(LZ+.064+d)),-LX+BL-.004,LX-BL+.004,(0,0,s))
H=PF-FL
def sm(t): t=max(0,min(1,t)); return t*t*(3-2*t)
def curve(P,h): # smooth through the points
    for (a,x),(b,y) in zip(P,P[1:]):
        if a<=h<=b: return x+(y-x)*sm((h-a)/(b-a))
    return P[-1][1]
turn=[(0,.060),(.008,.068),(.020,.0725),(.060,.0725),(.080,.066),(.094,.0565),(.102,.0565),(.114,.066),(.135,.0745),(.160,.0725),(.176,.060),(.186,.0545)]
top=[(.735,.066),(.744,.058),(.752,.058),(.766,.074),(.790,.0845),(.815,.0845),(.838,.074),(.848,.062),(.856,.062),(.870,.076),(.900,.0885),(.930,.0885),(.956,.076),(.968,.064),(.978,.064),(.986,.070),(1.0,.070)]
vase=[(.186,.0545),(.215,.0565),(.30,.0580),(.42,.0600),(.54,.0665),(.64,.0770),(.700,.0800),(.735,.0660)]
RIBS=16; SEG=RIBS*6
def leg(sx,z):
    hs=[h for h,_ in turn]+[turn[i][0]+(turn[i+1][0]-turn[i][0])*k/2 for i in range(len(turn)-1) for k in(1,)]
    hs+=[h for h,_ in top]+[top[i][0]+(top[i+1][0]-top[i][0])*k/2 for i in range(len(top)-1) for k in(1,)]
    hs+=[.186,.194,.199,.204,.209,.214,.220,.228,.26,.31,.37,.43,.49,.54,.58,.62,.645,.660,.668]+[.672+.0045*i for i in range(9)]+[.714,.722,.735]; hs=sorted(set(round(h,5) for h in hs)); rows=[];uvs=[]
    for h in hs:
        r=curve(turn,h) if h<.186 else curve(vase,h) if h<.735 else curve(top,h); row=[]
        for k in range(SEG+1):
            p=((k/6)%1)*2-1; rr=r
            if .186<h<.735: # ribs that end in points at the top and stand on a plain foot
                tip=.700-.030*abs(p)**1.0; foot=.200+.018*abs(p); on=sm((tip-h)/.0075+.5)*sm((h-foot)/.010+.5); w=r/.066
                rr=r-.0030*w+on*w*(.0032+.0058*math.sqrt(max(0,1-p*p)))
            a=2*PI*k/SEG; row.append((sx*LX+rr*math.cos(a),FL+h*H,z+rr*math.sin(a)))
        rows.append(row); uvs.append([(k/SEG,h) for k in range(SEG+1)])
    rows=[[(sx*LX,FL,z)]*(SEG+1)]+rows; uvs=[uvs[0]]+uvs; hs=[0]+hs; a,b=hs.index(.186),hs.index(.735)
    for q,k in((slice(0,a+1),2),(slice(a,b+1),1),(slice(b,None),2)): # Only the ribs need every point
        o=grid("Leg",[r[::k] for r in rows[q]],[r[::k] for r in uvs[q]],"goldpaint",55)
        if sum((Vector((p.center.x-sx*LX,p.center.y+z,0))).dot(p.normal)*p.area for p in o.data.polygons)<0: o.data.flip_normals()
    cube("Block",(sx*LX,(-.099+PF)/2,z),(BL,(-.099-PF)/2,BL),"goldpaint",.004)
    end=abs(z)>LZ*.9
    for ex,ez in([(sx,0),(0,1 if z>0 else -1)] if end else [(sx,0)]): # a dark ribbed panel let into the block
        for i in range(7):
            q=(i-3)*.0160; c=(sx*LX+ex*(BL-.001)+(q if ez else 0),-.176,z+ez*(BL-.001)+(q if ex else 0))
            tube("PanelRib",[(c[0],-.176-.054,c[2]),(c[0],-.176+.054,c[2])],.0078,"darkwood",12)
for sx in(-1,1):
    for z in zs: leg(sx,z)
