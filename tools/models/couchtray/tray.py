# Drinks tray that drops into the couch charging-pad recess (measured 250 x 110 x 8 mm deep).
# Shallow tray: floor rests on the recess floor, walls fill the recess (can't slide), lip rises
# 8 mm above the tray floor (~2.4 mm above the border). Lifts straight out for cleaning.
import numpy as np, manifold3d as m3, struct, os
RW,RD,RH=239.9,101.1,8.0    # recess FLOOR, from fit tests v1+v2 (v2 still had ~2 mm width, ~3 mm length play)
CLR=0.3                    # per side
R=10.0                     # outer corner radius (bigger than the recess corner so it can't bind)
FLOOR=1.6; LIP=8.4; WALL=1.6; CH=0.6
W,D=RW-2*CLR,RD-2*CLR; H=FLOOR+LIP
def rr(w,d,r):
    return m3.CrossSection.square([w-2*r,d-2*r],center=True).offset(r,m3.JoinType.Round,circular_segments=96)
def slab(w,d,r,z0,z1): return m3.Manifold.extrude(rr(w,d,r),z1-z0).translate([0,0,z0])
outer=slab(W,D,R,0,H-CH)+m3.Manifold.hull(slab(W,D,R,H-CH,H-CH+0.01)+slab(W-2*CH,D-2*CH,R-CH,H-0.01,H))   # chamfered top edge
outer=m3.Manifold.hull(slab(W-2*0.5,D-2*0.5,R-0.5,0,0.01)+slab(W,D,R,0.5,0.51))+slab(W,D,R,0.5,H-CH)+m3.Manifold.hull(slab(W,D,R,H-CH,H-CH+0.01)+slab(W-2*CH,D-2*CH,R-CH,H-0.01,H))  # 0.5 mm bottom chamfer: lead-in + no elephant foot
iw,idp,ir=W-2*WALL,D-2*WALL,R-WALL
cav=slab(iw,idp,ir,FLOOR,H+1)
lead=m3.Manifold.hull(slab(iw,idp,ir,H-CH,H-CH+0.01)+slab(iw+2*CH,idp+2*CH,ir+CH,H+0.01,H+0.02))
tray=outer-cav-lead
print('size',W,D,H,'vol cm3',round(tray.volume()/1000,1),'pieces',len(tray.decompose()))
O='/home/user/vf1-recomp/build/exports/couchtray/'
mm=tray.to_mesh(); V=mm.vert_properties[:,:3]; F=mm.tri_verts
T=V[F].astype('<f4'); n=np.zeros((len(F),3),'<f4')
with open(O+'couch_tray.stl','wb') as f:
    f.write(b'\0'*80+struct.pack('<I',len(F)))
    a=np.zeros(len(F),np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')])); a['v']=T.reshape(-1,9); f.write(a.tobytes())
src=open('/home/user/vf1-recomp/tools/models/chess/make3mf160.py').read().split("fine=dict")[0]
g={}; exec(src,g); g['C']=O
g['build']('couch_tray.3mf',[('couch_tray',O+'couch_tray.stl',128,128)],
  dict(g['BEST'],layer_height='0.16',wall_loops='2',top_shell_layers='6',top_shell_thickness='1.0',bottom_shell_layers='4',sparse_infill_density='15%',sparse_infill_pattern='gyroid',top_surface_pattern='monotonicline',top_surface_speed=['40'],only_one_wall_top='1',
       brim_type='no_brim',raft_layers='0',ironing_type='no ironing',timelapse_type='0'))

# quick fit test: 2 mm tall outline ring of the tray's base (~10 min)
ring=slab(W,D,R,0,2.0)-slab(W-6,D-6,R-3,-1,3)
mm=ring.to_mesh(); F=mm.tri_verts; a=np.zeros(len(F),np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')])); a['v']=mm.vert_properties[:,:3][F].reshape(-1,9)
open(O+'couch_tray_fit_ring.stl','wb').write(b'\0'*80+struct.pack('<I',len(F))+a.tobytes())
g['build']('couch_tray_fit_ring.3mf',[('fit_ring',O+'couch_tray_fit_ring.stl',128,128)],dict(g['BEST'],layer_height='0.2',wall_loops='3',brim_type='no_brim',timelapse_type='0'))
