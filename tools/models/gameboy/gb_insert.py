# Game Boy (DMG) travel-case insert, sized to the user's original: 229 x 219 x 35 mm (0.5 mm under 230 x 220).
# Top: 2 cart-case pockets | console bay | 2 cart-case pockets. Front strip: camera | 4 AA | loose carts flat.
import numpy as np, manifold3d as m3
M=m3.Manifold
O='/home/user/vf1-recomp/build/exports/gameboy/insert/'
def box(x0,x1,y0,y1,z0,z1): return M.cube([x1-x0,y1-y0,z1-z0]).translate([x0,y0,z0])
F=2.0   # 45-degree fillet where every wall meets the floor
def pocket(x0,x1,y0,y1,z0,z1):
    pts=[[x,y,z] for z,d in ((z0,F),(z0+F,0)) for x in (x0+d,x1-d) for y in (y0+d,y1-d)]
    return M.hull_points(pts)+box(x0,x1,y0,y1,z0+F-0.01,z1)
TW,TL,H=229.0,219.0,35.0; W=1.26; FL=2.2   # 3 nozzle lines; floor 8 layers
# upper block columns: case | console | case
dw=90+1.5; cw=(TW-4*W-dw)/2              # console bay 91.5 wide; case pockets fill the rest (~65.9, dust case 64)
X=[W, W+cw, 2*W+cw, 2*W+cw+dw, 3*W+cw+dw, 3*W+2*cw+dw]
dl=148+1.5                                  # console bay length 149.5
sy1=TL-W; sy0=sy1-dl                        # upper block spans to the back wall
strip0=W; strip1=sy0-W                      # front strip depth
P=[pocket(X[2],X[3],sy0,sy1,FL,H+1)]
cl=(dl-W)/2
for x0,x1 in ((X[0],X[1]),(X[4],X[5])):
    P+=[pocket(x0,x1,sy0,sy0+cl,FL,H+1), pocket(x0,x1,sy1-cl,sy1,FL,H+1)]
# front strip: camera | AA (4 side by side, long axis front-back) | loose carts flat, long side across
aa_w=2*14.5+2.0; cart_w=65.5+2.0           # AAs stacked 2 x 2
cam_w=TW-4*W-aa_w-cart_w
bx=[W, W+cam_w, 2*W+cam_w, 2*W+cam_w+aa_w, 3*W+cam_w+aa_w, 3*W+cam_w+aa_w+cart_w]
for k in range(3): P.append(pocket(bx[2*k],bx[2*k+1],strip0,strip1,FL,H+1))
ins=box(0,TW,0,TL,0,H)-M.batch_boolean(P,m3.OpType.Add)
# finger scoops (rounded notches): console bay side walls, front wall of each strip bay, case pocket dividers
sc=[]
ym=(sy0+sy1)/2
for xx in (X[1]+W/2, X[3]+W/2):   # walls between console and case pockets
    sc.append(M.cylinder(W+4,14,14,48).rotate([0,90,0]).translate([xx-(W+4)/2,ym,H+4]))
for k in range(3):
    xm=(bx[2*k]+bx[2*k+1])/2; sc.append(M.cylinder(W+4,12,12,48).rotate([90,0,0]).translate([xm,W+2,H+3]))
for x0,x1 in ((X[0],X[1]),(X[4],X[5])):
    sc.append(M.cylinder(W+4,12,12,48).rotate([90,0,0]).translate([(x0+x1)/2,sy0+cl+W/2+(W+4)/2,H+3]))
ins=ins-M.batch_boolean(sc,m3.OpType.Add)
cx=(X[2]+X[3])/2
ins=ins-(M.cylinder(FL+2,12,12,48).translate([cx,ym,-1])+M.cylinder(1.0,13.0,12,48).translate([cx,ym,-0.01])+M.cylinder(1.0,12,13.0,48).translate([cx,ym,FL-0.99]))   # push-up hole, chamfered both edges
def save(m,name):
    t=m.to_mesh();V=np.asarray(t.vert_properties)[:,:3];F=np.asarray(t.tri_verts);T=V[F]
    nn=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]);nn/=np.linalg.norm(nn,axis=1,keepdims=True)+1e-12
    r=np.zeros(len(F),np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')]));r['n']=nn;r['v']=T.reshape(-1,9)
    open(O+name,'wb').write(name.encode().ljust(80,b' ')+np.uint32(len(F)).tobytes()+r.tobytes())
save(ins,'gb_insert.stl')
print(f'insert {TW} x {TL} x {H} | console {dw} x {dl} | case pockets {cw:.1f} x {cl:.1f} | strip depth {strip1-strip0:.1f} | camera {cam_w:.1f} | AA {aa_w:.1f} | carts {cart_w:.1f} (stack {int((H-FL)//9)} deep) | parts {len(ins.decompose())}')
