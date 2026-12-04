# Bedside side-caddy: open box glued to a table side. Flat back for gluing, low front so things lift out,
# original stylised monstera leaves embossed on the front. All mm.
import numpy as np, manifold3d as m3
M=m3.Manifold; CS=m3.CrossSection
O='/home/user/vf1-recomp/build/exports/caddy/'
L,D=235.0,50.0          # length along the table side, depth out from it
HB,HF=95.0,45.0         # back height, front height
W=2.0; FL=2.4; EMB=0.8
def box(x0,x1,y0,y1,z0,z1): return M.cube([x1-x0,y1-y0,z1-z0]).translate([x0,y0,z0])
# side profile (y = out from table, z = up): back tall, sloping down to the low front
prof=CS([[(0,0),(D,0),(D,HF),(D*0.55,HF+(HB-HF)*0.25),(0,HB)]])
outer=M.extrude(prof,L).rotate([0,90,0]).rotate([0,0,0])        # extrude along x
outer=M.extrude(prof,L)                                          # in (y,z) plane, along "x" after mapping below
def yz_to_xyz(m): return m.rotate([90,0,90])                     # prof x->y, prof y->z, extrude->x
outer=yz_to_xyz(M.extrude(prof,L))
inner_prof=CS([[(W,FL),(D-W,FL),(D-W,HF+20),(W,HB+20)]])
inner=yz_to_xyz(M.extrude(inner_prof,L-2*W)).translate([W,0,0])
body=outer-inner
# fillet the inside floor edges a little (strength + easy scoop-out)
r=4.0
for yy,s in ((W,1),(D-W,-1)):
    body=body+yz_to_xyz(M.extrude(CS([[(yy,FL),(yy+s*r,FL),(yy,FL+r)]] if s>0 else [[(yy,FL),(yy,FL+r),(yy+s*r,FL)]]),L-2*W)).translate([W,0,0])
# ---- original stylised monstera leaf (2D), embossed on the front face ----
def leaf(h):
    t=np.linspace(0,2*np.pi,90,endpoint=False)
    blade=[(0.42*h*np.sin(a)*(1-0.15*np.cos(a)), h*(0.5-0.5*np.cos(a))*0.95) for a in t]   # heart-ish oval, tip at top
    lf=CS([blade])
    for k,(side,frac) in enumerate([(s,f) for f in (0.25,0.45,0.65) for s in (-1,1)]):     # edge slits
        y=h*frac; ang=0.35*side
        lf=lf-CS([[(0,y),(side*0.6*h,y+0.18*h),(side*0.6*h,y+0.24*h),(side*0.12*h,y+0.05*h)]])
    for s in (-1,1):                                                                        # fenestration holes
        for f in (0.33,0.55):
            c=np.array([s*0.14*h,h*f]); lf=lf-CS([[tuple(c+np.array([0.045*h*np.cos(a),0.025*h*np.sin(a)])) for a in t[::6]]])
    lf=lf-CS([[(-0.012*h,0.05*h),(0.012*h,0.05*h),(0.012*h,0.9*h),(-0.012*h,0.9*h)]])        # midrib line
    stem=CS([[(-0.03*h,0),(0.03*h,0),(0.02*h,-0.25*h),(-0.02*h,-0.25*h)]])
    return lf+stem
def place(cs,x,z,deg):
    return M.extrude(cs.rotate(deg),EMB).rotate([90,0,0]).translate([x,D+EMB,z])   # onto front face (y=D, facing +y)
leaves=[place(leaf(34),40,8,-25),place(leaf(40),95,4,10),place(leaf(30),150,9,-12),place(leaf(36),200,5,22)]
front_band=box(0,L,D-0.01,D+EMB+0.01,FL,HF-1.5)
emb=M.batch_boolean(leaves,m3.OpType.Add)^front_band
caddy=body+emb
def save(m,name):
    t=m.to_mesh();V=np.asarray(t.vert_properties)[:,:3];F=np.asarray(t.tri_verts);T=V[F]
    nn=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]);nn/=np.linalg.norm(nn,axis=1,keepdims=True)+1e-12
    r=np.zeros(len(F),np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')]));r['n']=nn;r['v']=T.reshape(-1,9)
    open(O+name,'wb').write(name.encode().ljust(80,b' ')+np.uint32(len(F)).tobytes()+r.tobytes())
save(caddy,'bedside_caddy.stl')
save(caddy.rotate([90,0,0]).translate([0,0,0]),'bedside_caddy_PRINT_on_back.stl')
b=caddy.bounding_box(); print('size',[round(b[i+3]-b[i],1) for i in range(3)],'parts',len(caddy.decompose()),'vol cm3',round(caddy.volume()/1000,1))
