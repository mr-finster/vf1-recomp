# Bedside caddy with the user's (purchased) monstera pattern as a seamless raised texture on front + both ends.
import sys, numpy as np, manifold3d as m3
from PIL import Image, ImageFilter
S='/home/user/vf1-recomp/tools/models/caddy/bedside_caddy.py'
src=open(S).read().replace("PLAIN='--plain' in sys.argv","PLAIN=True")
src=src[:src.index("def save(")]
exec(src)
O='/home/user/vf1-recomp/build/exports/caddy/'
TILE_MM=float(sys.argv[1]) if len(sys.argv)>1 else 60.0   # one 660-px repeat = this many mm
RELIEF=0.6; EMBED=0.4; RES=0.25
im=Image.open(O+'monstera_src.webp').convert('RGB')
a=np.asarray(im).astype(float)
mask=((a[:,:,1]-a[:,:,0])>40).astype(np.uint8)*255          # leaf = raised, veins/holes/background = flat
tile=Image.fromarray(mask[:660,:660]).filter(ImageFilter.GaussianBlur(1.2))   # one seamless repeat, softened edges
T=np.asarray(tile).astype(float)/255.0
def h(u,v):   # wrap-around bilinear sample -> seamless
    px=(u/TILE_MM*660)%660; py=(-v/TILE_MM*660)%660
    x0=np.floor(px).astype(int)%660; y0=np.floor(py).astype(int)%660; x1=(x0+1)%660; y1=(y0+1)%660
    fx=px-np.floor(px); fy=py-np.floor(py)
    return (T[y0,x0]*(1-fx)*(1-fy)+T[y0,x1]*fx*(1-fy)+T[y1,x0]*(1-fx)*fy+T[y1,x1]*fx*fy)
def slab(u0,u1,zmax,to_world):
    us=np.arange(u0,u1+1e-9,RES); zs=np.arange(0.4,zmax+1e-9,RES)
    U,Z=np.meshgrid(us,zs); top=EMBED+RELIEF*h(U,Z)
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
front=slab(uf0,uf1,HF+1,lambda V:np.c_[RC+(V[:,0]-uf0),D-EMBED+V[:,2],V[:,1]])       # y=D face, outward +y
right=slab(ur0,ur0+e,HB,lambda V:np.c_[L-EMBED+V[:,2],e-(V[:,0]-ur0),V[:,1]])       # x=L face, outward +x
clip=M.extrude(plan(-2),HB+5) ^ (yz(M.extrude(side(0),L+10)).translate([-5,0,0]) + box(-5,L+5,D-1,D+3,0,HF))     # stop the texture at the curved top edge
tex=(left+front+right)^clip
caddy=body+tex
def save(m,name):
    t=m.to_mesh();V=np.asarray(t.vert_properties)[:,:3];F=np.asarray(t.tri_verts);T_=V[F]
    nn=np.cross(T_[:,1]-T_[:,0],T_[:,2]-T_[:,0]);nn/=np.linalg.norm(nn,axis=1,keepdims=True)+1e-12
    r=np.zeros(len(F),np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')]));r['n']=nn;r['v']=T_.reshape(-1,9)
    open(O+name,'wb').write(name.encode().ljust(80,b' ')+np.uint32(len(F)).tobytes()+r.tobytes())
save(caddy,'bedside_caddy_monstera.stl')
b=caddy.bounding_box(); print('size',[round(b[i+3]-b[i],1) for i in range(3)],'parts',len(caddy.decompose()),'vol',round(caddy.volume()/1000,1),'tris',caddy.num_tri())
