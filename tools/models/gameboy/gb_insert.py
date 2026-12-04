# Game Boy (DMG) travel-case insert: console bay, 4 cart-case pockets, AA bay, loose-cart rack.
# All sizes in mm; item sizes from published specs + clearance. Run from repo root.
import numpy as np, manifold3d as m3
M=m3.Manifold
O='/home/user/vf1-recomp/build/exports/gameboy/insert/'
def box(x0,x1,y0,y1,z0,z1): return M.cube([x1-x0,y1-y0,z1-z0]).translate([x0,y0,z0])
# ---- items (published) + clearance ----
DMG=(90,148,32);   DMG_CL=1.25            # console W x L x T
CASE=(64,72,15);   CASE_CL=1.5            # cart dust case (check yours!)
CART=(57,65.5,9);  CART_CL=0.8            # bare cart W x H x T (7.5-9 published)
AA=(14.5,50.5);    AA_CL=0.6
W=1.8; FL=2.0; H=30.0                     # wall, floor, overall height
# ---- layout (x across, y front->back) ----
cw,cl=CASE[0]+2*CASE_CL, CASE[1]+2*CASE_CL         # case pocket 67 x 75
dw,dl=DMG[0]+2*DMG_CL, DMG[1]+2*DMG_CL             # console bay 92.5 x 150.5
X=[W, W+cw, W+cw+W, W+cw+W+dw, W+cw+W+dw+W, W+cw+W+dw+W+cw]   # column edges
TW=X[-1]+W
UL=max(dl,2*cl+W)                                   # upper block length
bay_y0=0+W; bay_y1=bay_y0+58                        # bottom strip (front)
up_y0=bay_y1+W; up_y1=up_y0+UL
TL=up_y1+W
pockets=[]
# console bay (centre column, full upper length)
pockets.append(box(X[2],X[3],up_y0,up_y1,FL,H+1))
# 4 case pockets (2 each side)
for x0,x1 in ((X[0],X[1]),(X[4],X[5])):
    pockets.append(box(x0,x1,up_y0,up_y0+cl,FL,H+1))
    pockets.append(box(x0,x1,up_y1-cl,up_y1,FL,H+1))
# bottom strip: AA bay (4 lying side by side) on the left, cart rack on the right
aa_w=4*AA[0]+2*AA_CL+1; aa_l=AA[1]+2*AA_CL
ax0=W; pockets.append(box(ax0,ax0+aa_w,bay_y0,bay_y0+aa_l,FL+(H-FL-AA[0]-3),H+1))   # shallow bay: batteries sit near the top
rx0=ax0+aa_w+W; slot=CART[2]+CART_CL
n=int((TW-W-rx0+W)//(slot+W))
cart_d=26.0                                          # carts stand on their long edge, top half exposed to grab
for k in range(n):
    x=rx0+k*(slot+W); pockets.append(box(x,x+slot,bay_y0+(58-(CART[0]+CART_CL))/2,bay_y0+(58+(CART[0]+CART_CL))/2,H-cart_d,H+1))
body=box(0,TW,0,TL,0,H)
# chamfered vertical corners (soft-case friendly)
c=6
body=body-M.batch_boolean([M.cube([c*2,c*2,H+2]).rotate([0,0,45]).translate([x,y,-1]) for x,y in ((0,-c*1.414),(TW,-c*1.414),(0,TL-c*1.414),(TW,TL-c*1.414))],m3.OpType.Add) if False else body
ins=body-M.batch_boolean(pockets,m3.OpType.Add)
# finger scoops: half-cylinders cut down into the walls beside the console and case pockets
sc=[]
for yy in ((up_y0+up_y1)/2,):
    for xx in (X[2]-W/2,X[3]+W/2):
        sc.append(M.cylinder(W+2,13,13,48).rotate([0,90,0]).translate([xx-(W+2)/2,yy,H+3]))
for x0,x1 in ((X[0],X[1]),(X[4],X[5])):
    for y in (up_y0+cl/2,up_y1-cl/2):
        xm=(x0+x1)/2; sc.append(M.cylinder(W+2,11,11,48).rotate([90,0,0]).translate([xm,y+ (cl/2) +W/2+1 if y<(up_y0+up_y1)/2 else y-cl/2-W/2+1,H+2]))
ins=ins-M.batch_boolean(sc,m3.OpType.Add)
# floor holes under console bay (lighter, push-up from below)
ins=ins-M.cylinder(FL+2,12,12,48).translate([(X[2]+X[3])/2,(up_y0+up_y1)/2,-1])
def save(m,name):
    t=m.to_mesh();V=np.asarray(t.vert_properties)[:,:3];F=np.asarray(t.tri_verts);T=V[F]
    nn=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]);nn/=np.linalg.norm(nn,axis=1,keepdims=True)+1e-12
    r=np.zeros(len(F),np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')]));r['n']=nn;r['v']=T.reshape(-1,9)
    open(O+name,'wb').write(name.encode().ljust(80,b' ')+np.uint32(len(F)).tobytes()+r.tobytes())
save(ins,'gb_insert.stl')
print(f'insert {TW:.1f} x {TL:.1f} x {H} mm | console bay {dw} x {dl} | case pockets {cw} x {cl} | AA bay {aa_w:.1f} x {aa_l:.1f} | {n} cart slots {slot:.1f} wide | parts {len(ins.decompose())} | vol {ins.volume()/1000:.0f} cm3')
