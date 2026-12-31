import numpy as np, os, sys, math
from PIL import Image, ImageDraw, ImageFont, ImageFilter
from scipy.spatial import cKDTree
from scipy.ndimage import gaussian_filter
T=sys.argv[1]; F=sys.argv[2]
rng=np.random.default_rng(7)
def noise(h,w,fy,fx,p=1.0):
    "tileable noise: gaussian band in frequency, fy,fx = cycles over the picture"
    n=np.fft.fft2(rng.standard_normal((h,w)))
    ky=np.fft.fftfreq(h)[:,None]*h; kx=np.fft.fftfreq(w)[None]*w
    r=np.sqrt((ky/fy)**2+(kx/fx)**2)
    o=np.real(np.fft.ifft2(n*np.exp(-r**2*0.5)*np.where(r>0,1,0))); o-=o.mean(); return o/o.std()
def fbm(h,w,fy,fx,oc=5,g=.55):
    s=0;a=1
    for i in range(oc): s=s+a*noise(h,w,fy*2**i,fx*2**i); a*=g
    return s/s.std()
def save(n,a): Image.fromarray(np.clip(a*255+.5,0,255).astype(np.uint8)).save(f"{T}/{n}.png")
def game(n,c,h,w,hh): # for the game: smaller, and how high the surface stands (about 2 deviations each way) in the alpha
    a=np.concatenate([c if c.shape[-1]==3 else np.repeat(c[...,None],3,-1),(.5+.2*(h-h.mean())/h.std())[...,None]],-1); k=(a.shape[0]//hh,a.shape[1]//w)
    a=a[:hh*k[0],:w*k[1]].reshape(hh,k[0],w,k[1],4).mean((1,3)); os.makedirs(f"{T}/game",exist_ok=True)
    Image.fromarray(np.clip(a*255+.5,0,255).astype(np.uint8)).save(f"{T}/game/{n}.png",optimize=True)
def normal(n,h,k):
    dx=(np.roll(h,-1,1)-np.roll(h,1,1))*k; dy=(np.roll(h,-1,0)-np.roll(h,1,0))*k
    v=np.stack([-dx,dy,np.ones_like(h)],-1); v/=np.linalg.norm(v,axis=-1,keepdims=True); save(n,v*.5+.5)
def rough(n,r): # glTF: G=rough, B=metal
    save(n,np.stack([np.ones_like(r),r,np.zeros_like(r)],-1))
def mix(a,b,t): t=np.clip(t,0,1)[...,None]; return np.array(a)/255*(1-t)+np.array(b)/255*t
# cloth, 0.20 m
N=1024
y,x=np.mgrid[0:N,0:N]/N
tw=np.sin(2*np.pi*(150*x+150*y))*.5+np.sin(2*np.pi*(150*x-75*y))*.25
fz=noise(N,N,190,190); fb=noise(N,N,30,160)+noise(N,N,160,30)
sp=fbm(N,N,3,3,4)
base=mix((4,82,14),(14,118,24),.5+.10*fz+.07*fb+.05*sp+.05*tw)
save("cloth",base); normal("cloth_n",tw*.35+fz*.35+fb*.25,.42)
# red wood, 1.2 x .3 m, grain along x
H,W=768,3072
warp=noise(H,W,2,1.6)*.10+noise(H,W,5,4)*.02
yy=np.mgrid[0:H,0:W][0]/H
rings=.5+.5*np.sin(2*np.pi*(9*(yy)+1.6*warp*6)); rings=rings**1.6
fine=noise(H,W,170,5); pores=np.clip(noise(H,W,230,16)-1.5,0,2)
fig=noise(H,W,3,14)
t=.42+.30*(rings-.5)+.10*fine+.07*fig
c=mix((74,8,10),(150,24,22),t)*(1-.30*np.clip(pores,0,1))[...,None]
save("wood",c); rough("wood_r",np.clip(.20+.04*fine+.10*pores,.1,.6)); normal("wood_n",-pores*.5+fine*.08,.35)
from scipy.ndimage import zoom
game("wood",zoom(c,(1,1024/W*1.0,1),order=1,mode="grid-wrap",grid_mode=True),zoom(-pores*.5+fine*.08,(1,1024/W),order=1,mode="grid-wrap",grid_mode=True),1024,256)
# maple shaft, 1.0 x .1
H,W=256,2048
t=.5+.22*noise(H,W,40,2)+.12*noise(H,W,9,2)
save("maple",mix((196,150,92),(236,204,150),t))
# leather, .12 m
pts=rng.random((2600,2)); 
allp=np.concatenate([pts+[i,j] for i in(-1,0,1) for j in(-1,0,1)])
keep=np.all((allp>-.12)&(allp<1.12),1); tr=cKDTree(allp[keep])
d,_=tr.query(np.stack([x.ravel(),y.ravel()],-1),k=2)
cell=np.clip((d[:,1]-d[:,0]).reshape(N,N)*60,0,1); cell=gaussian_filter(cell,1.2,mode='wrap')
h=cell+.15*noise(N,N,120,120)+.25*noise(N,N,8,8)
sp=fbm(N,N,2,2,5)
save("leather",mix((206,192,166),(243,235,218),.62+.13*sp+.25*(cell-.6)))
game("leather",mix((206,192,166),(243,235,218),.62+.13*sp+.25*(cell-.6)),h,512,512); normal("leather_n",h,1.5); rough("leather_r",np.clip(.58-.14*cell+.04*sp,.3,.8))
# brushed silver, streaks along x, .5 m
s=noise(1024,1024,400,3); s2=noise(1024,1024,60,2)
save("silver",mix((190,188,182),(232,230,224),.5+.12*s+.12*s2)); normal("silver_n",s,.16); game("silver",mix((190,188,182),(232,230,224),.5+.08*s+.04*s2),s,512,512)
a=np.stack([np.ones((N,N)),np.clip(.34+.05*s+.04*s2,.2,.6),np.ones((N,N))*.55],-1); save("silver_r",a)
# floor: planks 2.4 m
M=2048; img=np.zeros((M,M,3)); r=np.zeros((M,M)); hh=np.zeros((M,M)); rows=16; ph=M//rows
g1=noise(M,M,300,7); g2=noise(M,M,40,3)
for i in range(rows):
    off=int(rng.integers(0,M)); L=[off]; 
    for k in range(3):
        a0=off+k*M//3+(int(rng.integers(-60,60)) if k else 0); a1=off+(k+1)*M//3
        sh=rng.uniform(-.28,.28); idx=np.arange(a0,a0+M//3+200)%M
        roll=int(rng.integers(0,M)); sl=slice(i*ph,(i+1)*ph)
        t=.45+sh+.13*np.roll(g1,roll,1)[sl][:,idx]+.12*np.roll(g2,roll,0)[sl][:,idx]
        img[sl.start:sl.stop,idx]=mix((40,22,13),(112,66,38),t); r[sl.start:sl.stop,idx]=.30+.08*sh
        for q in(-1,0,1): hh[sl.start:sl.stop,(a0+q)%M]=-1; img[sl.start:sl.stop,(a0+q)%M]*=.35
    for q in(0,1): hh[(i*ph+q)%M]=-1; img[(i*ph+q)%M]*=.35
save("floor",img); rough("floor_r",np.clip(r+.05*g1*.5,.15,.7)); normal("floor_n",hh*1.0+g1*.05,.7)
# carpet 3.6 x 5.0 m
W,H=2160,3000; im=Image.new("RGB",(W,H),(98,16,22)); d=ImageDraw.Draw(im)
def fr(m,c,w): d.rectangle((m,m,W-m,H-m),outline=c,width=w)
d.rectangle((0,0,W,H),fill=(16,20,44)); fr(36,(176,134,66),10); d.rectangle((250,250,W-250,H-250),fill=(104,16,22)); fr(236,(176,134,66),14); fr(268,(150,110,54),4)
def eight(cx,cy,R,c,w=9):
    p=[]; 
    for k in range(16):
        rr=R*(1 if k%2==0 else .62); p.append((cx+rr*math.cos(k*math.pi/8),cy+rr*math.sin(k*math.pi/8)))
    d.line(p+[p[0],p[1]],fill=c,width=w,joint="curve")
for i in range(9):
    for j in range(13):
        cx=340+i*(W-680)/8; cy=340+j*(H-680)/12
        if (i+j)%2==0: eight(cx,cy,64,(150,104,50),7); d.ellipse((cx-15,cy-15,cx+15,cy+15),fill=(30,34,66))
        else: d.ellipse((cx-9,cy-9,cx+9,cy+9),fill=(150,104,50))
n=13
for k in range(n):
    x0=143+k*(W-286)/(n-1)
    for y0 in(143,H-143): eight(x0,y0,46,(170,128,62),6)
n=19
for k in range(1,n-1):
    y0=143+k*(H-286)/(n-1)
    for x0 in(143,W-143): eight(x0,y0,46,(170,128,62),6)
a=np.asarray(im.filter(ImageFilter.GaussianBlur(1.2)))/255.
q=rng.standard_normal((H,W)); q=gaussian_filter(q,.8,mode='wrap'); q/=q.std()
save("carpet",a*(1+.13*q)[...,None]); 
q=rng.standard_normal((512,512)); q=gaussian_filter(q,1.1,mode='wrap'); normal("carpet_n",q/q.std(),.5)
# balls
col={1:(242,186,16),2:(18,60,168),3:(206,28,30),4:(92,34,132),5:(240,106,22),6:(12,112,62),7:(126,22,32),8:(14,14,16)}
w,h=2048,1024; iv=(244,240,226)
font=ImageFont.truetype(F,150)
for b in range(16):
    im=Image.new("RGB",(w,h),iv if b==0 or b>8 else col[b]); d=ImageDraw.Draw(im)
    if b==0:
        for u,v in((0,.5),(.25,.5),(.5,.5),(.75,.5)):
            for q in(0,1): d.ellipse(((u+q)*w-26,v*h-26,(u+q)*w+26,v*h+26),fill=(200,22,26))
        d.rectangle((0,0,w,26),fill=(200,22,26)); d.rectangle((0,h-26,w,h),fill=(200,22,26))
    else:
        if b>8: d.rectangle((0,h*.5-h*.185,w,h*.5+h*.185),fill=col[b-8])
        for u in(.25,.75):
            R=146; d.ellipse((u*w-R,h/2-R,u*w+R,h/2+R),fill=iv)
            s=str(b); d.text((u*w,h/2+4),s,font=font,fill=(16,16,18),anchor="mm")
            if b in(6,9): d.rectangle((u*w-44,h/2+66,u*w+44,h/2+78),fill=(16,16,18))
    im.save(f"{T}/ball{b}.png")
# surroundings for reflections
w,h=1024,512
yy,xx=np.mgrid[0:h,0:w]; el=90-(yy+.5)/h*180; az=(xx+.5)/w*360
e=np.zeros((h,w,3)); e[:]=np.array([.030,.024,.020]); e*=(1+.8*np.clip(el/90,-1,1))[...,None]
def box(a0,a1,e0,e1,c,s=1.2):
    m=np.clip(np.minimum(az-a0,a1-az)/s,0,1)*np.clip(np.minimum(el-e0,e1-el)/s,0,1); e[:]=e+m[...,None]*np.array(c)
for a in(20,65,110,155,200,245,290,335): box(a,a+22,22,34,(.22,.18,.13)); box(a+6,a+16,-4,10,(.35,.22,.12),4)
for a in(0,180): box(a+20,a+160,58,64,(2.6,2.4,2.1),2)
m=np.max(e,-1); ex=np.ceil(np.log2(np.maximum(m,1e-9))); rgb=np.clip(e/ (2.0**ex)[...,None]*256,0,255).astype(np.uint8)
rgbe=np.dstack([rgb,(ex+128).astype(np.uint8)])
open(f"{T}/room.hdr","wb").write(b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y %d +X %d\n"%(h,w)+rgbe.tobytes())
# ---------------- the snooker and American tables: their cloths, dark mahogany, tan leather, a dark satin rail
rng=np.random.default_rng(7)
N=1024
y,x=np.mgrid[0:N,0:N]/N
tw=np.sin(2*np.pi*(150*x+150*y))*.5+np.sin(2*np.pi*(150*x-75*y))*.25
fz=noise(N,N,190,190); fb=noise(N,N,30,160)+noise(N,N,160,30); sp=fbm(N,N,3,3,4)
k=.5+.07*fz+.05*fb+.035*sp+.05*tw
save("cloth_snooker",mix((3,78,17),(11,110,26),k)); save("cloth_blue",mix((3,60,138),(9,96,186),k))
normal("cloth_fine_n",tw*.35+fz*.30+fb*.20,.34)
H,W=768,3072 # dark mahogany, 1.2 x .3 m, grain along x
warp=noise(H,W,2,1.6)*.10+noise(H,W,5,4)*.02; yy=np.mgrid[0:H,0:W][0]/H
rings=(.5+.5*np.sin(2*np.pi*(7*yy+1.6*warp*6)))**1.5; fine=noise(H,W,170,5); pores=np.clip(noise(H,W,230,16)-1.4,0,2)
c=mix((34,9,8),(88,28,20),.42+.32*(rings-.5)+.11*fine+.07*noise(H,W,3,14))*(1-.35*np.clip(pores,0,1))[...,None]; save("mahogany",c)
rough("mahogany_r",np.clip(.22+.03*fine+.09*pores,.1,.6)); normal("mahogany_n",-pores*.5+fine*.08,.30)
game("mahogany",zoom(c,(1,1024/W,1),order=1,mode="grid-wrap",grid_mode=True),zoom(-pores*.5+fine*.08,(1,1024/W),order=1,mode="grid-wrap",grid_mode=True),1024,256)
a=np.asarray(Image.open(T+"/leather.png")).astype(float)/255; l=a.mean(-1); l=(l-l.mean())/l.std(); s2=fbm(a.shape[0],a.shape[1],2,2,5)
save("tan",mix((168,118,70),(218,172,116),.60+.12*l+.05*s2))
f=noise(N,N,260,260); g=noise(N,N,110,110) # dark satin rail top with a fine tooth
save("charcoal",mix((30,31,34),(46,47,51),.5+.10*f+.06*sp)); rough("charcoal_r",np.clip(.40+.03*f,.2,.6)); normal("charcoal_n",f*.5+g*.4,.30)
