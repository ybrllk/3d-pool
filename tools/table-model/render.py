import bpy,json,sys,math,time
from mathutils import Vector
B,shot,w,spp,out=sys.argv[1],sys.argv[2],int(sys.argv[3]),int(sys.argv[4]),sys.argv[5]; thr=int(sys.argv[6]) if len(sys.argv)>6 else 0
bpy.ops.wm.open_mainfile(filepath=B+"/out/table.blend"); sc=bpy.context.scene
import addon_utils; addon_utils.enable("cycles",default_set=True)
sc.render.engine="CYCLES"; c=sc.cycles; c.device="CPU"; c.samples=spp; c.use_adaptive_sampling=True; c.adaptive_threshold=.02; c.max_bounces=8; c.diffuse_bounces=4; c.glossy_bounces=4; c.caustics_reflective=False; c.sample_clamp_indirect=6
try: c.use_denoising=True; c.denoiser="OPENIMAGEDENOISE"
except Exception as e: print("denoise",e); c.use_denoising=False
if thr: sc.render.threads_mode="FIXED"; sc.render.threads=thr
sc.render.resolution_x=w; sc.render.resolution_y=w*9//16; sc.view_settings.view_transform="AgX"; sc.view_settings.look="AgX - Punchy"; sc.view_settings.exposure=.30
G=lambda x,y,z:Vector((x,-z,y))
W=bpy.data.worlds.new("W"); sc.world=W; W.use_nodes=True; n=W.node_tree; e=n.nodes.new("ShaderNodeTexEnvironment"); e.image=bpy.data.images.load(B+"/tex/room.hdr"); n.links.new(e.outputs[0],n.nodes["Background"].inputs[0]); n.nodes["Background"].inputs[1].default_value=1
def area(p,at,sx,sy,pw,col):
    l=bpy.data.lights.new("L","AREA"); l.shape="RECTANGLE"; l.size=sx; l.size_y=sy; l.energy=pw; l.color=col; o=bpy.data.objects.new("L",l); sc.collection.objects.link(o); o.location=G(*p); o.rotation_euler=(G(*at)-G(*p)).to_track_quat("-Z","Y").to_euler(); o.visible_camera=False; return o
for z in(-.85,0,.85): area((0,1.45,z),(0,0,z),.62,.34,30,(1,.93,.82))
area((-3.6,1.6,3.6),(0,-.3,0),1.8,1.0,95,(1,.84,.66)); area((3.6,1.5,3.2),(0,-.35,0),1.8,1.0,95,(.86,.91,1))
for s in(-1,1):
    for q in(-3.6,-1.2,1.2,3.6): area((s*4.9,2.3,q),(s*5.2,0,q),.6,.2,26,(1,.74,.46))
    for q in(-3,0,3): area((q,2.3,s*5.9),(q,0,s*6.2),.6,.2,26,(1,.74,.46))
k=json.load(open(B+"/cams.json"))[shot]; cd=bpy.data.cameras.new("C"); o=bpy.data.objects.new("C",cd); sc.collection.objects.link(o); sc.camera=o
o.location=G(*k["pos"]); o.rotation_euler=(G(*k["at"])-G(*k["pos"])).to_track_quat("-Z","Y").to_euler(); cd.sensor_fit="VERTICAL"; cd.angle_y=math.radians(k["fov"]); cd.clip_start=.01
sc.render.filepath=out; t=time.time(); bpy.ops.render.render(write_still=True); print("SECONDS",shot,round(time.time()-t))
