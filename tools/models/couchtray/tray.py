# Drinks tray that drops into the couch charging-pad recess (measured 250 x 110 x 8 mm deep).
# Shallow tray: floor rests on the recess floor, walls fill the recess (can't slide), lip rises
# 8 mm above the tray floor (~2.4 mm above the border). Lifts straight out for cleaning.
import numpy as np, manifold3d as m3, struct, os
RW,RD,RH=250.0,110.0,8.0   # recess
CLR=0.3                    # per side
R=10.0                     # outer corner radius (bigger than the recess corner so it can't bind)
FLOOR=2.0; LIP=8.0; WALL=2.4; CH=0.6
W,D=RW-2*CLR,RD-2*CLR; H=FLOOR+LIP
def rr(w,d,r):
    return m3.CrossSection.square([w-2*r,d-2*r],center=True).offset(r,m3.JoinType.Round,circular_segments=96)
def slab(w,d,r,z0,z1): return m3.Manifold.extrude(rr(w,d,r),z1-z0).translate([0,0,z0])
outer=slab(W,D,R,0,H-CH)+m3.Manifold.hull(slab(W,D,R,H-CH,H-CH+0.01)+slab(W-2*CH,D-2*CH,R-CH,H-0.01,H))   # chamfered top edge
outer=m3.Manifold.hull(slab(W-2*0.5,D-2*0.5,R-0.5,0,0.01)+slab(W,D,R,0.5,0.51))+slab(W,D,R,0.5,H-CH)+m3.Manifold.hull(slab(W,D,R,H-CH,H-CH+0.01)+slab(W-2*CH,D-2*CH,R-CH,H-0.01,H))  # 0.5 mm bottom chamfer: lead-in + no elephant foot
# front corner tabs: the recess front wall angles out ~8 mm into the dip ends (dip ends ~x=+-96 mm, from photo)
DIPX=96.0; TL=7.0; TH=4.2
for sx in (-1,1):
    x0,x1=sorted((sx*(DIPX+TL),sx*DIPX)); y0=-RD/2+CLR
    xt=sx*(DIPX+TL)-sx*CLR*2.2; xd=sx*DIPX-sx*CLR   # clearance off the angled face and the dip side
    pts=[[xt,y0+0.01,0],[xd,y0-TH+CLR,0],[xd,y0+3,0],[xt,y0+3,0]]
    outer=outer+m3.Manifold.hull_points(pts+[[x,y,H-CH] for x,y,_ in pts])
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
  dict(g['BEST'],layer_height='0.12',wall_loops='3',top_shell_layers='6',bottom_shell_layers='5',sparse_infill_density='15%',
       brim_type='no_brim',raft_layers='0',ironing_type='top',timelapse_type='0'))
