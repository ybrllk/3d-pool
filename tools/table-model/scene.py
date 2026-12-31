def picture_scene(): # A hall, balls and a cue, only for pictures
    global R,cam,eye,ball,seg,flat
    # ---------------------------------------------------------------- balls and cue
    R=g["r"]; random.seed(5); cam=json.load(open(B+"/cams_%s.json"%KIND))
    eye=Vector(cam["hero"]["pos"])
    if KIND=="american": eye=Vector((.10,.62,.45)) # So that both cameras can read the numbers
    def ball(b,x,z,q):
        n,m=64,32; rows=[];uvs=[]
        for j in range(m+1):
            th=PI*j/m; rows.append([(R*math.sin(th)*math.cos(2*PI*k/n),R*math.cos(th),R*math.sin(th)*math.sin(2*PI*k/n)) for k in range(n+1)]); uvs.append([(1-k/n,1-j/m) for k in range(n+1)])
        rows=[[tuple(q@Vector(p)+Vector((x,R,z))) for p in r] for r in rows]
        o=grid(f"Ball{b}",rows,uvs,(f"b{b}" if KIND!="snooker" else f"s{0 if b==0 else 1 if b<16 else b-14}"),60); c=Vector(G(x,R,z))
        if sum((p.center-c).dot(p.normal) for p in o.data.polygons)<0: o.data.flip_normals()
    for b,x,z in g["balls"]:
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
    flat("Carpet",-HX-.75,-HZ-.80,HX+.75,HZ+.80,FL+.0005,"carpet",1,True); cube("CarpetEdge",(0,FL-.003,0),(HX+.755,.003,HZ+.805),"under",0)
    for i in range(4):
        X=i%2==0; s=1 if i<2 else -1; w=RM[1] if X else RM[0]; f=RM[0] if X else RM[1]
        def W(n,q,y,h,t,m,bv=.006,o=0): cube(n,(s*(f-o),y,q) if X else (q,y,s*(f-o)),(t,h[1],h[0]) if X else (h[0],h[1],t),m,bv,(1.2,.3))
        W("Wall",0,FL+1.7,(w,1.7),.03,"wall",0); W("Wains",0,FL+.55,(w,.55),.03,"wains",0,.03); W("Rail2",0,FL+1.12,(w,.035),.055,"wains",.01,.04); W("Skirting",0,FL+.08,(w,.08),.045,"wains",.01,.04)
        k=int(w*2/.9); 
        for j in range(k): W("Raised",-w+(j+.5)*2*w/k,FL+.60,(w/k-.09,.36),.018,"wains",.012,.065)

def rest():
    "a long rest on brass hooks along one side"
    before=set(sc.objects)
    x,y=-(HX-.045),-.262
    a,b=Vector((x-.012,y+.012,-1.30)),Vector((x-.012,y-.004,1.02)); d=(b-a).normalized()
    tube("Rest",[a+(b-a)*i/8 for i in range(9)],[.0125-.0045*i/8 for i in range(9)],"maple",24)
    tube("RestEnd",[a-d*.02,a+d*.10],.0135,"iron",24)
    for q in((1,1),(1,-1)): m=b+d*.006; tube("RestHead",[m+Vector((q[0]*.022,q[1]*.022,0)),m-Vector((q[0]*.022,q[1]*.022,0))],.0032,"brass",12)
    tube("RestHead",[b-d*.03,b+d*.010],.0095,"brass",20)
    for z in(-.95,.72):
        p=[(x+.075,-.100,z),(x+.070,-.150,z),(x+.050,-.205,z),(x+.022,-.255,z),(x+.004,-.279,z),(x-.014,-.284,z),(x-.030,-.272,z),(x-.036,-.252,z)]
        P3=[]
        for i in range(len(p)-1):
            for k in range(4): P3.append(tuple(Vector(p[i]).lerp(Vector(p[i+1]),k/4)))
        tube("Hook",P3+[p[-1]],.0042,"brass",12); tube("HookPlate",[(x+.078,-.1005,z),(x+.078,-.106,z)],.016,"brass",20)
    for o in set(sc.objects)-before: o["alone"]=1 # Only one of it
if KIND=="snooker": rest()
if not GAME: picture_scene()
