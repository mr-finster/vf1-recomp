# Bedside side-caddy v2: slimmer, taller front, rounded, original line-art monstera leaves on the front.
import numpy as np, manifold3d as m3
M=m3.Manifold; CS=m3.CrossSection
O='/home/user/vf1-recomp/build/exports/caddy/'
L,D=235.0,32.0          # length, depth out from the table (slimmer)
HB,HF=48.0,36.0         # back height, front height (taller front)
W=2.0; FL=2.4; RC=10.0  # wall, floor, plan corner radius
LW=1.0; EMB=0.7         # line width and height of the leaf drawing
def box(x0,x1,y0,y1,z0,z1): return M.cube([x1-x0,y1-y0,z1-z0]).translate([x0,y0,z0])
def plan(inset):        # rounded on the front corners, square at the back (flat to the table)
    r=max(RC-inset,0.5); n=24
    pts=[(inset,inset)]  # back-left (y=0 is the back)
    pts+=[(inset,inset)]
    pts=[(L-inset,inset)]
    for a in np.linspace(0,np.pi/2,n): pts.append((L-RC+ r*np.cos(a)*0+ (r*np.sin(a))*0 + (L-inset-r)-(L-RC)+r*np.cos(a), D-inset-r+r*np.sin(a)))
    for a in np.linspace(np.pi/2,np.pi,n): pts.append((inset+r+r*np.cos(a), D-inset-r+r*np.sin(a)))
    pts.append((inset,inset))
    return CS([pts])
def side(extra):        # (y,z) profile: tall back, smooth curve down to the front
    n=40; t=np.linspace(0,1,n)
    top=[(D*u, HB+extra-(HB-HF)*(3*u*u-2*u*u*u)) for u in t]          # smoothstep curve back->front
    return CS([[(0,-1),(D,-1)]+top[::-1]])
def yz(m): return m.rotate([90,0,90])
outer=M.extrude(plan(0),HB+5) ^ yz(M.extrude(side(0),L+2)).translate([-1,0,0])
inner=M.extrude(plan(W),HB+20).translate([0,0,FL]) ^ yz(M.extrude(side(30),L+2)).translate([-1,0,0])
body=outer-inner
# ---- rounded top rim: lower the walls by W/2 and run a W/2-radius bead along the wall centre line ----
def ztop(y): u=np.clip(y/D,0,1); return HB-(HB-HF)*(3*u*u-2*u*u*u)
RR=W/2
body=body ^ yz(M.extrude(side(-RR),L+2)).translate([-1,0,0])
mid=np.array(plan(W/2).to_polygons()[0])
pts=[]
for a_,b_ in zip(mid,np.roll(mid,-1,0)):
    n_=max(2,int(np.hypot(*(b_-a_))/1.0)+1)
    for t_ in np.linspace(0,1,n_,endpoint=False): pts.append(a_+(b_-a_)*t_)
pts=np.array(pts); P3=[(x,y,ztop(y)-RR) for x,y in pts]
sph=M.sphere(RR,16)
caps=[M.hull_points(np.vstack([np.asarray(sph.translate(list(P3[i])).to_mesh().vert_properties)[:,:3],np.asarray(sph.translate(list(P3[(i+1)%len(P3)])).to_mesh().vert_properties)[:,:3]])) for i in range(len(P3))]
body=body+M.batch_boolean(caps,m3.OpType.Add)
# ---- organic geometric pattern: raised Voronoi cell lines on the front ----
rng=np.random.default_rng(7)
fx0,fx1,fz0,fz1=RC,L-RC,FL+1.5,HF-2.5
seeds=[]
for i,x in enumerate(np.linspace(fx0-8,fx1+8,15)):
    for z in np.linspace(fz0-6,fz1+6,4):
        seeds.append((x+rng.uniform(-6,6)+(4 if int(round((z-fz0)/8))%2 else 0), z+rng.uniform(-3,3)))
seeds=np.array(seeds)
BIG=CS([[(fx0-40,fz0-40),(fx1+40,fz0-40),(fx1+40,fz1+40),(fx0-40,fz1+40)]])
cells=[]
for i,p in enumerate(seeds):
    c=BIG
    for j,q in enumerate(seeds):
        if i==j or np.hypot(*(p-q))>40: continue
        m=(p+q)/2; n=(q-p)/np.linalg.norm(q-p); t=np.array([-n[1],n[0]])
        poly=[m+t*300,m-t*300,m-t*300-n*300,m+t*300-n*300]
        ar=sum(a[0]*b[1]-b[0]*a[1] for a,b in zip(poly,poly[1:]+poly[:1]))
        if ar<0: poly=poly[::-1]
        hp=CS([[tuple(v) for v in poly]])   # half-plane on p's side
        c=c^hp
    cells.append(c.offset(-LW/2,m3.JoinType.Round).offset(-1.2,m3.JoinType.Round).offset(1.2,m3.JoinType.Round))   # rounded, organic cells
region=CS([[(fx0,fz0),(fx1,fz0),(fx1,fz1),(fx0,fz1)]])
pattern=(region-CS.batch_boolean(cells,m3.OpType.Add))^region
pat=M.extrude(pattern,EMB).rotate([90,0,0]).translate([0,D+EMB,0])
print('cells',sum(1 for c in cells if c.area()>1),'pattern area',round(pattern.area()),'of',round(region.area()))
import sys
PLAIN='--plain' in sys.argv
caddy=body if PLAIN else body+pat
def save(m,name):
    t=m.to_mesh();V=np.asarray(t.vert_properties)[:,:3];F=np.asarray(t.tri_verts);T=V[F]
    nn=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]);nn/=np.linalg.norm(nn,axis=1,keepdims=True)+1e-12
    r=np.zeros(len(F),np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')]));r['n']=nn;r['v']=T.reshape(-1,9)
    open(O+name,'wb').write(name.encode().ljust(80,b' ')+np.uint32(len(F)).tobytes()+r.tobytes())
save(caddy,'bedside_caddy.stl')
P2=caddy.rotate([90,0,0]); bb=P2.bounding_box(); save(P2.translate([-bb[0],-bb[1],-bb[2]]),('bedside_caddy_plain_PRINT_on_back.stl' if PLAIN else 'bedside_caddy_PRINT_on_back.stl'))
b=caddy.bounding_box(); print('size',[round(b[i+3]-b[i],1) for i in range(3)],'parts',len(caddy.decompose()),'vol cm3',round(caddy.volume()/1000,1))
