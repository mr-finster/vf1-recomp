# Bedside side-caddy v2: slimmer, taller front, rounded, original line-art monstera leaves on the front.
import numpy as np, manifold3d as m3
M=m3.Manifold; CS=m3.CrossSection
O='/home/user/vf1-recomp/build/exports/caddy/'
L,D=235.0,40.0          # length, depth out from the table (slimmer)
HB,HF=95.0,58.0         # back height, front height (taller front)
W=2.0; FL=2.4; RC=10.0  # wall, floor, plan corner radius
LW=0.9; EMB=0.7         # line width and height of the leaf drawing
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
# ---- original line-art monstera (2D outlines + veins) ----
def leaf(h, flip=1):
    t=np.linspace(0,2*np.pi,120,endpoint=False)
    blade=CS([[(flip*0.46*h*np.sin(a)*(1-0.12*np.cos(a)), h*(0.5-0.5*np.cos(a))) for a in t]])
    cuts=[]
    for f,s in ((0.22,-1),(0.38,1),(0.42,-1),(0.58,1),(0.62,-1),(0.76,1)):      # deep side splits
        y=h*f; cuts.append(CS([[(0.02*h*s,y),(s*0.7*h,y+0.10*h),(s*0.7*h,y+0.16*h),(0.04*h*s,y+0.035*h)]]))
    shape=blade-CS.batch_boolean(cuts,m3.OpType.Add)
    outline=shape-shape.offset(-LW,m3.JoinType.Round)
    veins=[CS([[(-LW/2,0.04*h),(LW/2,0.04*h),(LW/2,0.93*h),(-LW/2,0.93*h)]])]             # midrib
    for f,s in ((0.2,-1),(0.31,1),(0.4,-1),(0.5,1),(0.6,-1),(0.69,1),(0.8,-1)):          # side veins up to the splits
        y=h*f; veins.append(CS([[(0,y),(s*0.38*h,y+0.08*h),(s*0.38*h,y+0.08*h+LW),(0,y+LW)]]))
    holes=[]
    for f,s in ((0.3,1),(0.48,-1),(0.52,1),(0.68,-1)):                                    # fenestration rings
        c=(s*0.2*h,f*h); e=CS([[(c[0]+0.05*h*np.cos(a),c[1]+0.025*h*np.sin(a)) for a in t[::4]]])
        holes.append(e-e.offset(-LW,m3.JoinType.Round))
    stem=CS([[(-LW/2,0.04*h),(LW/2,0.04*h),(LW/2+0.02*h,-0.3*h),(-LW/2+0.02*h,-0.3*h)]])
    art=CS.batch_boolean([outline,stem]+[v^shape for v in veins]+holes,m3.OpType.Add)
    return art
def put(cs,x,z,deg): return M.extrude(cs.rotate(deg),EMB).rotate([90,0,0]).translate([x,D+EMB,z])
leaves=[put(leaf(46),25,6,-30),put(leaf(52,-1),78,-2,15),put(leaf(40),135,10,-8),put(leaf(50,-1),190,0,25),put(leaf(34),228,16,-35)]
face=box(RC,L-RC,D-0.01,D+EMB+0.01,FL+1,HF-3)        # keep the drawing on the flat part of the front
caddy=body+(M.batch_boolean(leaves,m3.OpType.Add)^face)
def save(m,name):
    t=m.to_mesh();V=np.asarray(t.vert_properties)[:,:3];F=np.asarray(t.tri_verts);T=V[F]
    nn=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]);nn/=np.linalg.norm(nn,axis=1,keepdims=True)+1e-12
    r=np.zeros(len(F),np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')]));r['n']=nn;r['v']=T.reshape(-1,9)
    open(O+name,'wb').write(name.encode().ljust(80,b' ')+np.uint32(len(F)).tobytes()+r.tobytes())
save(caddy,'bedside_caddy.stl')
save(caddy.rotate([-90,0,0]),'bedside_caddy_PRINT_on_back.stl')
b=caddy.bounding_box(); print('size',[round(b[i+3]-b[i],1) for i in range(3)],'parts',len(caddy.decompose()),'vol cm3',round(caddy.volume()/1000,1))
