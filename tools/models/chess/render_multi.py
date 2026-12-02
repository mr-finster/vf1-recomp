# per-pixel z-buffer + shadow map renderer, numpy only
import numpy as np, struct, zlib
def load_stl(p):
    d=open(p,'rb').read();n=struct.unpack('<I',d[80:84])[0]
    return np.frombuffer(d[84:],np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')]),count=n)['v'].reshape(-1,3,3).astype(np.float64)
def raster(TR,W,H,proj,want_bary=False):
    zb=np.full((H,W),np.inf); ids=np.full((H,W),-1)
    P=proj(TR)  # (n,3,3): px,py,depth
    for k,t in enumerate(P):
        X,Y,Z=t[:,0],t[:,1],t[:,2]
        x0,x1=int(max(0,np.floor(X.min()))),int(min(W-1,np.ceil(X.max())));y0,y1=int(max(0,np.floor(Y.min()))),int(min(H-1,np.ceil(Y.max())))
        if x1<x0 or y1<y0: continue
        den=(Y[1]-Y[2])*(X[0]-X[2])+(X[2]-X[1])*(Y[0]-Y[2])
        if abs(den)<1e-9: continue
        ys,xs=np.mgrid[y0:y1+1,x0:x1+1]
        a=((Y[1]-Y[2])*(xs-X[2])+(X[2]-X[1])*(ys-Y[2]))/den;b=((Y[2]-Y[0])*(xs-X[2])+(X[0]-X[2])*(ys-Y[2]))/den
        m=(a>=-1e-3)&(b>=-1e-3)&(a+b<=1+1e-3); z=a*Z[0]+b*Z[1]+(1-a-b)*Z[2]
        sub=zb[y0:y1+1,x0:x1+1]; si=ids[y0:y1+1,x0:x1+1]; u=m&(z<sub); sub[u]=z[u]; si[u]=k
    return zb,ids
def rot(yaw,pitch):
    Ry=np.array([[np.cos(yaw),-np.sin(yaw),0],[np.sin(yaw),np.cos(yaw),0],[0,0,1.]]);Rx=np.array([[1,0,0],[0,np.cos(pitch),-np.sin(pitch)],[0,np.sin(pitch),np.cos(pitch)]]);return Rx@Ry
def render(T,out,yaw,pitch,rgb=(235,234,228),cols=None,res=1200,bg=(232,233,236),light=(-0.45,-0.6,0.66),ground=True):
    if ground:
        lo,hi=T.reshape(-1,3).min(0),T.reshape(-1,3).max(0);c=(lo+hi)/2;s=(hi-lo).max()*3
        g=np.array([[[c[0]-s,c[1]-s,lo[2]],[c[0]+s,c[1]-s,lo[2]],[c[0]+s,c[1]+s,lo[2]]],[[c[0]-s,c[1]-s,lo[2]],[c[0]+s,c[1]+s,lo[2]],[c[0]-s,c[1]+s,lo[2]]]])
        T=np.concatenate([T,g]); isg=np.r_[np.zeros(len(T)-2,bool),[True,True]]
        if cols is not None: cols=np.r_[cols,np.zeros((2,3))]
    else: isg=np.zeros(len(T),bool)
    L=np.array(light,float);L/=np.linalg.norm(L)
    R=rot(yaw,pitch); obj=T[~isg].reshape(-1,3)@R.T
    span=max(np.ptp(obj[:,0]),np.ptp(obj[:,2]))*1.25; cx=(obj[:,0].min()+obj[:,0].max())/2; cz=(obj[:,2].min()+obj[:,2].max())/2
    cam=lambda TT:np.stack([((TT@R.T)[...,0]-cx)/span*res+res/2, res/2-((TT@R.T)[...,2]-cz)/span*res, (TT@R.T)[...,1]],-1)
    zb,ids=raster(T,res,res,cam)
    # shadow map from the light: basis with -L as view dir
    up=np.array([0,0,1.]);ax=np.cross(up,L);ax/=np.linalg.norm(ax);ay=np.cross(L,ax)
    oo=T[~isg].reshape(-1,3); SM=2048; u=oo@ax; v=oo@ay; su=max(np.ptp(u),np.ptp(v))*1.1; uc,vc=(u.min()+u.max())/2,(v.min()+v.max())/2
    lp=lambda TT:np.stack([(TT@ax-uc)/su*SM+SM/2,(TT@ay-vc)/su*SM+SM/2,-(TT@L)],-1)
    szb,_=raster(T[~isg],SM,SM,lp)
    nrm=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]);nrm/=np.linalg.norm(nrm,axis=1,keepdims=True)+1e-12
    img=np.zeros((res,res,3));img[:]=bg
    ys,xs=np.nonzero(ids>=0); k=ids[ys,xs]
    # back-project pixel to world: interpolate via inverse of cam using depth
    Rt=R.T; X=(xs-res/2)/res*span+cx; Z=(res/2-ys)/res*span+cz; Yd=zb[ys,xs]
    world=np.stack([X,Yd,Z],-1)@R
    lpts=lp(world); sx=np.clip(lpts[:,0].astype(int),0,SM-1); sy=np.clip(lpts[:,1].astype(int),0,SM-1)
    lit=lpts[:,2] <= szb[sy,sx]+0.6
    n=nrm[k]; n=np.where((n@np.array([0,0,1.]))[:,None]<-2,n,n)
    vd=-(np.array([0,1.,0])@R); n=np.where(((n@vd)<0)[:,None],-n,n)
    diff=np.clip(n@L,0,1)*lit
    objc=np.array(cols,float)[k] if cols is not None else np.array(rgb,float)
    base=np.where(isg[k][:,None],np.array(bg,float)*np.array([0.98,0.98,0.98]),objc)
    shade=0.38+0.62*diff
    img[ys,xs]=base*shade[:,None]
    arr=img.clip(0,255).astype(np.uint8); H=W=res
    raw=b"".join(b"\x00"+arr[y].tobytes() for y in range(H))
    ch=lambda t,d:struct.pack(">I",len(d))+t+d+struct.pack(">I",zlib.crc32(t+d)&0xffffffff)
    open(out,"wb").write(b"\x89PNG\r\n\x1a\n"+ch(b"IHDR",struct.pack(">IIBBBBB",W,H,8,2,0,0,0))+ch(b"IDAT",zlib.compress(raw,6))+ch(b"IEND",b""))
    print('->',out)
