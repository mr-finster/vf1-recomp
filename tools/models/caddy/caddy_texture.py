# Bedside caddy with the user's (purchased) monstera pattern as a seamless raised texture on front + both ends.
import sys, numpy as np, manifold3d as m3
from PIL import Image, ImageFilter
S='/home/user/vf1-recomp/tools/models/caddy/bedside_caddy.py'
src=open(S).read().replace("PLAIN='--plain' in sys.argv","PLAIN=True")
src=src[:src.index("def save(")]
exec(src)
O='/home/user/vf1-recomp/build/exports/caddy/'
TILE_MM=float(sys.argv[1]) if len(sys.argv)>1 else 60.0   # one 660-px repeat = this many mm
RELIEF=0.6; EMBED=0.4; RES=0.1; REC=0.5; PI=3.0   # recessed panel depth and inset
im=Image.open(O+'monstera_src.webp').convert('RGB')
a=np.asarray(im).astype(float)
mask=((a[:,:,1]-a[:,:,0])>40).astype(np.uint8)*255          # leaf = raised, veins/holes/background = flat
tile=Image.fromarray(mask[:660,:660]).filter(ImageFilter.GaussianBlur(3.5))   # soft, smooth edges   # one seamless repeat, softened edges
T=np.asarray(tile).astype(float)/255.0
def h(u,v):   # wrap-around bilinear sample -> seamless
    px=(u/TILE_MM*660)%660; py=(-v/TILE_MM*660)%660
    x0=np.floor(px).astype(int)%660; y0=np.floor(py).astype(int)%660; x1=(x0+1)%660; y1=(y0+1)%660
    fx=px-np.floor(px); fy=py-np.floor(py)
    return (T[y0,x0]*(1-fx)*(1-fy)+T[y0,x1]*fx*(1-fy)+T[y1,x0]*(1-fx)*fy+T[y1,x1]*fx*fy)
def whole_only(H,margin):
    # keep only leaves that sit fully inside the panel: label leaf blobs (veins bridged), drop any touching the border margin
    B=H>0.5; ny,nx=B.shape
    Bd=B.copy()
    for dy,dx in ((1,0),(-1,0),(0,1),(0,-1),(1,1),(-1,-1),(1,-1),(-1,1)):
        for k in (): Bd|=np.roll(np.roll(B,dy*k,0),dx*k,1)
    lab=np.zeros(B.shape,int); n=0
    for j0,i0 in zip(*np.nonzero(Bd)):
        if lab[j0,i0]: continue
        n+=1; st=[(j0,i0)]; lab[j0,i0]=n
        while st:
            j,i=st.pop()
            for jj,ii in ((j+1,i),(j-1,i),(j,i+1),(j,i-1)):
                if 0<=jj<ny and 0<=ii<nx and Bd[jj,ii] and not lab[jj,ii]: lab[jj,ii]=n; st.append((jj,ii))
    m=int(margin/RES); edge=set(np.unique(np.r_[lab[:m].ravel(),lab[-m:].ravel(),lab[:,:m].ravel(),lab[:,-m:].ravel()]))
    small={k for k,c in zip(*np.unique(lab,return_counts=True)) if k and c*RES*RES<20}   # stray fragments
    keep=~np.isin(lab,list((edge|small)-{0})); print('leaf blobs',n,'cut off at edges',len(edge-{0}))
    K=keep&B
    for _ in range(8):   # grow the kept leaves just enough to keep their soft edges, drop every other faint fringe
        K=K|np.roll(K,1,0)|np.roll(K,-1,0)|np.roll(K,1,1)|np.roll(K,-1,1)
    return H*K
def slab(u0,u1,zmax,to_world,filt=None,zmin=0.4):
    us=np.arange(u0,u1+1e-9,RES); zs=np.arange(zmin,zmax+1e-9,RES)
    U,Z=np.meshgrid(us,zs); hh=h(U,Z); hh=filt(hh) if filt else hh; top=EMBED+RELIEF*hh
    ny,nx=top.shape; idx=lambda j,i,k:(j*nx+i)*2+k
    V=np.zeros((ny*nx*2,3)); V[0::2]=np.c_[U.ravel(),Z.ravel(),top.ravel()]; V[1::2]=np.c_[U.ravel(),Z.ravel(),np.zeros(nx*ny)]
    J,I=np.meshgrid(np.arange(ny-1),np.arange(nx-1),indexing='ij');J=J.ravel();I=I.ravel()
    a_,b_,c_,d_=idx(J,I,0),idx(J,I+1,0),idx(J+1,I+1,0),idx(J+1,I,0)
    F=[np.c_[a_,b_,c_],np.c_[a_,c_,d_],np.c_[a_+1,c_+1,b_+1],np.c_[a_+1,d_+1,c_+1]]
    ring=[(0,i) for i in range(nx)]+[(j,nx-1) for j in range(1,ny)]+[(ny-1,i) for i in range(nx-2,-1,-1)]+[(j,0) for j in range(ny-2,0,-1)]
    for (j0,i0),(j1,i1) in zip(ring,ring[1:]+ring[:1]):
        t0,t1,b0,b1=idx(j0,i0,0),idx(j1,i1,0),idx(j0,i0,1),idx(j1,i1,1); F+=[np.array([[t0,b0,b1]]),np.array([[t0,b1,t1]])]
    F=np.vstack(F).astype(np.uint32); W_=to_world(V)
    m=m3.Manifold(m3.Mesh(vert_properties=W_.astype(np.float32),tri_verts=F))
    if m.volume()<=0: m=m3.Manifold(m3.Mesh(vert_properties=W_.astype(np.float32),tri_verts=F[:,::-1].copy()))
    return m
arc=RC*np.pi/2; e=D-RC
uf0=e+arc; uf1=uf0+(L-2*RC); ur0=uf1+arc
left =slab(0,e,HB,lambda V:np.c_[EMBED-V[:,2],V[:,0],V[:,1]])                       # x=0 face, outward -x
px0,px1,pz0,pz1=RC+PI,L-RC-PI,PI,HF-PI-1.0
pan=CS([[(px0,pz0),(px1,pz0),(px1,pz1),(px0,pz1)]]).offset(-2,m3.JoinType.Round).offset(2,m3.JoinType.Round)
recess=M.extrude(pan,REC+1).rotate([90,0,0]).translate([0,D+1,0])        # shallow framed panel in the front
body=body-recess
front=slab(uf0+PI+1,uf1-PI-1,pz1-1,lambda V:np.c_[RC+(V[:,0]-uf0),D-REC-EMBED+V[:,2],V[:,1]],filt=lambda H:whole_only(H,1.0),zmin=pz0+1)       # y=D face, outward +y
right=slab(ur0,ur0+e,HB,lambda V:np.c_[L-EMBED+V[:,2],e-(V[:,0]-ur0),V[:,1]])       # x=L face, outward +x
clip=M.extrude(plan(-2),HB+5) ^ (yz(M.extrude(side(0),L+10)).translate([-5,0,0]) + box(-5,L+5,D-1,D+3,0,HF))     # stop the texture at the curved top edge
tex=front^clip   # front only: ends and inside stay plain
caddy=body+tex
def save(m,name):
    t=m.to_mesh();V=np.asarray(t.vert_properties)[:,:3];F=np.asarray(t.tri_verts);T_=V[F]
    nn=np.cross(T_[:,1]-T_[:,0],T_[:,2]-T_[:,0]);nn/=np.linalg.norm(nn,axis=1,keepdims=True)+1e-12
    r=np.zeros(len(F),np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')]));r['n']=nn;r['v']=T_.reshape(-1,9)
    open(O+name,'wb').write(name.encode().ljust(80,b' ')+np.uint32(len(F)).tobytes()+r.tobytes())
caddy=caddy.simplify(0.005)   # merge sub-micron slivers so the STL stays watertight in float32
save(caddy,'bedside_caddy_monstera.stl')
_t=caddy.to_mesh(); np.savez(O+'bedside_caddy_monstera_mesh.npz',V=np.asarray(_t.vert_properties)[:,:3].astype(np.float64),F=np.asarray(_t.tri_verts))   # exact topology for the 3mf
b=caddy.bounding_box(); print('size',[round(b[i+3]-b[i],1) for i in range(3)],'parts',len(caddy.decompose()),'vol',round(caddy.volume()/1000,1),'tris',caddy.num_tri())
