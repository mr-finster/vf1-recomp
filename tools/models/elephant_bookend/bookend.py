# Elephant bookend for Brenda (personal gift print): the user's L bookend (bookend2.stl) with its
# triangular wedge removed, + the Deco Elephant (SANCAN, MakerWorld) standing on the shelf behind the
# upright, trunk/tusks fused into it, as if holding the books up. One piece, prints upright, both on the bed.
import numpy as np, manifold3d as m3, os, struct, sys
sys.path.insert(0,os.path.dirname(__file__)); from load3mf import load
sys.path.insert(0,os.path.join(os.path.dirname(__file__),'../chess')); from render_multi import load_stl
S='/tmp/claude-0/-home-user-vf1-recomp/cbde4662-9ebc-5726-95cc-db308ae2c0f8/scratchpad/be/'
O='/home/user/vf1-recomp/build/exports/elephant_bookend/'
def M(V,T): return m3.Manifold(m3.Mesh(np.asarray(V,np.float32),np.asarray(T,np.uint32)))
T=load_stl(S+'b2.stl'); V,inv=np.unique(T.reshape(-1,3).round(4),axis=0,return_inverse=True)
be=M(V,inv.reshape(-1,3))
X0,X1,Y0,Y1,H=29.5,150.5,30.0,150.0,120.0; PT=2.0; UT=2.0        # base plate / upright thickness
keep=m3.Manifold.cube([X1-X0+2,Y1-Y0+2,PT]).translate([X0-1,Y0-1,-0.001])+m3.Manifold.cube([UT+1,Y1-Y0+2,H+2]).translate([X1-UT,Y0-1,-1])
be=be^keep                                   # wedge gone: plate + upright only
be=be+m3.Manifold.cube([8.0,Y1-Y0,PT]).translate([X1-8.0,Y0,0])   # square off the plate's rounded corners/bottom edge where it meets the upright (was leaving a notch)
be=be+m3.Manifold.cube([1.0+0.01,Y1-Y0,H]).translate([X1-0.01,Y0,0])   # upright 2 -> 3 mm, thickened towards the elephant so the trunk sinks 2 mm in
elV,elT=load(S+'el/3D/Objects/object_1.model')
SC=float(os.environ.get('SC',1.25)); EMBED=1.0
el=M(elV,elT).scale([SC]*3); b=el.bounding_box()
el=el.translate([X1-EMBED-b[0], (Y0+Y1)/2-(b[1]+b[4])/2, -b[2]])   # trunk end faces -x, into the upright; feet on the bed
part=be+el
pb=part.bounding_box()
print('SC',SC,'pieces',len(part.decompose()),'size',[round(pb[i+3]-pb[i],1) for i in range(3)],'vol cm3',round(part.volume()/1000,1))
mm=part.translate([-pb[0],-pb[1],0]).to_mesh(); F=mm.tri_verts
a=np.zeros(len(F),np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')])); a['v']=mm.vert_properties[:,:3][F].reshape(-1,9)
open(O+'elephant_bookend.stl','wb').write(b'\0'*80+struct.pack('<I',len(F))+a.tobytes())
src=open(os.path.join(os.path.dirname(__file__),'../chess/make3mf160.py')).read().split("fine=dict")[0]
g={}; exec(src,g); g['C']=O
g['build']('elephant_bookend.3mf',[('elephant_bookend',O+'elephant_bookend.stl',128,128)],
  dict(g['BEST'],layer_height='0.16',wall_loops='4',sparse_infill_density='15%',sparse_infill_pattern='gyroid',
       enable_support='1',support_type='tree(auto)',support_on_build_plate_only='0',support_threshold_angle='35',
       support_top_z_distance='0.2',brim_type='auto_brim',raft_layers='0',ironing_type='no ironing',timelapse_type='0'))
