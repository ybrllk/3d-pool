# ---------------------------------------------------------------- pocket leather, one skin from the pocket over the rail and down
LOW=(-.062,.046,.034,.7); FOLD=.008; POINTS=(120,72) # Points along it (corner, side). Its lower edge: height, how much deeper in the middle (corner, side), how round
def walk(p,sh):
    L=[0]
    for a,b in zip(p,p[1:]): L.append(L[-1]+math.hypot(a[0]-b[0],a[1]-b[1]))
    o=[];i=1
    for s in sh:
        d=s*L[-1]
        while i+1<len(p) and L[i]<d: i+=1
        t=max(0,min(1,(d-L[i-1])/max(1e-9,L[i]-L[i-1]))); o.append((p[i-1][0]+(p[i][0]-p[i-1][0])*t,p[i-1][1]+(p[i][1]-p[i-1][1])*t))
    return o,L[-1]
def leather(P):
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
    N=POINTS[0 if P["corner"] else 1]; sh=[i/N for i in range(N+1)]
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
        add(f,v+FOLD+t*.09)
    v+=.09+FOLD
    def low(i): return LOW[0]-(LOW[1] if P["corner"] else LOW[2])*math.sin(PI*sh[i])**LOW[3]
    K=16
    def skirt(i,t,lift=0):
        e=soft(ends(i)); o=outw(po[i]); y0=TOP-.009; y=y0+(low(i)-y0)*t; d=.0046+.0015*math.sin(PI*min(1,t*1.6))+.006*t**2.5+lift
        return (po[i][0]+o[0]*d*max(e,.35),y,po[i][1]+o[1]*d*max(e,.35))
    for k in range(1,K+1): add(lambda i,k=k:skirt(i,k/K),v+.11*k/K)
    grid("PocketLeather",rows,uvs,LEA,60,(sx*.5,1,sz*.5 if P["corner"] else 0),.0028)
    # piping along the lower edge and seams
    tube("Piping",[skirt(i,1,-.0012) for i in range(0,N+1)],.0024,LEA,10)
    def stitches(f,step,ln):
        pts=[Vector(f(i)) for i in range(N+1)]; q,_=None,None; L=[0]
        for a,b in zip(pts,pts[1:]): L.append(L[-1]+(b-a).length)
        d=.004
        def at(d):
            j=max(1,min(len(L)-1,next((k for k in range(len(L)) if L[k]>=d),len(L)-1))); return pts[j-1].lerp(pts[j],(d-L[j-1])/max(1e-9,L[j]-L[j-1]))
        while d+ln<L[-1]-.003: tube("Stitch",[at(d),at(d+ln*.5),at(d+ln)],[.0005,.00085,.0005],"thread",6); d+=step
    stitches(lambda i:skirt(i,.90 if P["corner"] else .88,.0003),.0062,.0042)
    stitches(lambda i:skirt(i,.17 if P["corner"] else .20,.0003),.0062,.0042)

