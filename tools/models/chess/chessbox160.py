import numpy as np, manifold3d as m3
M=m3.Manifold; O='/home/user/vf1-recomp/build/exports/chess/'
P=9.0; RIM=3.0; RX=6.0; RH=0.0; W=8*P+2*RX; D=4*P+RIM+RH; PL=4.0; H=12.0; GAP=0.6
AX_Y=D+GAP/2; AX_Z=H; KR=2.4; PIN=1.0      # 2.0 mm hole for a 1.75 filament pin
def save(m,name):
    t=m.to_mesh();V=np.asarray(t.vert_properties)[:,:3];F=np.asarray(t.tri_verts);T=V[F]
    n=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]);n/=np.linalg.norm(n,axis=1,keepdims=True)+1e-12
    r=np.zeros(len(F),np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')]));r['n']=n;r['v']=T.reshape(-1,9)
    open(O+name,'wb').write(name.encode().ljust(80,b' ')+np.uint32(len(F)).tobytes()+r.tobytes())
    b=m.bounding_box();print(name,[round(b[i+3]-b[i],1) for i in range(3)],'genus',m.genus(),'vol',round(m.volume()/1000,2))
def box(x0,x1,y0,y1,z0,z1): return M.cube([x1-x0,y1-y0,z1-z0]).translate([x0,y0,z0])
def xcyl(r,x0,x1,y,z,seg=40): return M.cylinder(x1-x0,r,r,seg).rotate([0,90,0]).translate([x0,y,z])
def wedge(x0,x1,pts):      # triangle in (y,z) extruded along x
    return M.hull_points([[x,y,z] for x in (x0,x1) for y,z in pts])
def half():   # front rim RIM, hinge-side rim RH (thin), end rims RX (hold the hinges)
    b=box(0,W,0,D,0,H)-box(RX,W-RX,RIM,D-RH,PL,H+1)
    b=b-box(RX,W-RX,RIM,D-RH,PL-1,PL+1)
    holes=[M.cylinder(2.2,1.6,1.6,24).translate([RX+P*(i+.5),RIM+P*(j+.5),PL-3]) for i in range(8) for j in range(4)]
    b=b-M.batch_boolean(holes,m3.OpType.Add)
    return b ^ facet_block()
def facet_block(cv=4.0,cb=1.6,ct=1.2):
    # low-poly shell: 45-degree cut corners on the front, bevelled bottom and top outer edges;
    # the hinge side (y=D) stays square so the two halves meet flush
    def ring(i,z):
        return [(i+cv,i),(W-i-cv,i),(W-i,i+cv),(W-i,D+0.01),(i,D+0.01),(i,i+cv)]
    pts=[]
    for z,i in ((0,cb),(cb,0),(H-ct,0),(H,ct)):
        pts+=[[x,y,z] for x,y in ring(i,z)]
    return M.hull_points(pts)
A=half(); B=half().mirror([0,1,0]).translate([0,2*D+GAP,0])
# two small hinges hidden in the end rims: A owns the outer knuckle, B the inner one
KN={0:[(0,2.8),(W-2.8,W)],1:[(3.2,RX),(W-RX,W-3.2)]}
for own in (0,1):
    mine=M.batch_boolean([xcyl(KR,a,b,AX_Y,AX_Z) for a,b in KN[own]],m3.OpType.Add)
    clear=M.batch_boolean([xcyl(KR+0.4,a-0.2,b+0.2,AX_Y,AX_Z) for a,b in KN[1-own]],m3.OpType.Add)
    if own==0: A=A+mine-clear
    else: B=B+mine-clear
def xcone(x0,x1,r0,r1): # along x from x0 (radius r0) to x1 (radius r1)
    L=abs(x1-x0); c=M.cylinder(L,r0,r1,32).rotate([0,90,0])
    return (c if x1>x0 else c.mirror([1,0,0])).translate([x0,AX_Y,AX_Z])
B=B+xcone(3.4,1.6,1.3,0.5)+xcone(W-3.4,W-1.6,1.3,0.5)          # B's cone pins point outward
A=A-xcone(3.0,1.25,1.65,0.85)-xcone(W-3.0,W-1.25,1.65,0.85)      # A's cone sockets, 0.35 mm clear
# latch: flexible tab on B's front, hook clicks into a groove on A's front when closed
yF=2*D+GAP; tx0,tx1=W/2-5,W/2+5
# hidden detents: 0.5 mm bumps on A's front and end rims click into dimples on B
dets=[(W*0.25,RIM/2+0.4),(W*0.5,RIM/2+0.4),(W*0.75,RIM/2+0.4),(RX/2,D*0.35),(W-RX/2,D*0.35)]
A=A+M.batch_boolean([M.sphere(0.9,24).translate([x,y,H-0.4]) for x,y in dets],m3.OpType.Add)
B=B-M.batch_boolean([M.sphere(1.05,24).translate([x,2*AX_Y-y,H-0.4]) for x,y in dets],m3.OpType.Add)

save(A+B,'board_hinged.stl')
# tiles: printed top-face down (textured top), boss up; boss presses into the board hole
def tile():
    t=box(-4.42,4.42,-4.42,4.42,0,1.0)+M.cylinder(3.0,1.65,1.65,24)  # 3.3 boss into 3.2 hole
    return t-M.cylinder(5,1.15,1.15,24).translate([0,0,-1])
def grid(items,cols,pitch):
    return M.batch_boolean([it.translate([(k%cols)*pitch,(k//cols)*pitch,0]) for k,it in enumerate(items)],m3.OpType.Add)
TILES=grid([tile()]*32,8,10.0)
# low-poly pieces: peg (into tile), 45-degree foot, 8-sided bodies
def loft(rings,seg=8):   # stack of 8-sided rings (z, r), each band a convex hull
    parts=[]
    for (z0,r0),(z1,r1) in zip(rings,rings[1:]):
        if z1-z0<1e-6: continue
        parts.append(M.hull_points([[r*np.cos(t+np.pi/8),r*np.sin(t+np.pi/8),z] for z,r in ((z0-(0.02 if z0>0 else 0),r0),(z1,r1)) for t in np.linspace(0,2*np.pi,seg,endpoint=False)]))
    return M.batch_boolean(parts,m3.OpType.Add)
PLINTH=[(0,3.3),(0.9,3.3),(0.9,2.9),(1.5,2.9),(1.5,2.6)]
def foot(r=3.3): return loft(PLINTH)
def pawn():   # shorter, rounder head
    return loft(PLINTH+[(1.6,2.4),(5.4,1.4),(5.9,1.9),(6.3,1.9),(6.3,1.4),(6.9,2.0),(8.3,2.0),(8.9,1.3)])
def rook():
    r=loft(PLINTH+[(1.6,2.5),(8.0,1.9),(8.7,2.6),(11.4,2.6)])
    return r-M.batch_boolean([box(-0.45,0.45,-4,4,10.3,12).rotate([0,0,a]) for a in (0,90)],m3.OpType.Add)
def bishop():   # longer slim neck, head starts higher
    b=loft(PLINTH+[(1.6,2.5),(8.4,1.2),(9.4,1.1),(10.0,1.8),(12.2,1.8),(13.5,0.7),(14.0,0.0)])
    return b-box(-3,3,-0.25,0.25,11.6,14.5).rotate([0,30,0])
def queen():   # flared crown grows from the body (same facets), notched points, finial rising from the crown
    q=loft(PLINTH+[(1.6,2.6),(10.2,1.3),(12.6,2.4)])
    q=q-M.batch_boolean([box(-0.45,0.45,1.4,3,11.6,13.2).rotate([0,0,a]) for a in range(0,360,72)],m3.OpType.Add)
    q=q+loft([(12.58,1.1),(13.2,1.1),(14.1,0.0)])
    return max(q.decompose(),key=lambda c:c.volume())
def king():   # flared head grows from the body (same facets); cross rises from the top, arms chamfered underneath
    k=loft(PLINTH+[(1.6,2.6),(9.5,1.4),(11.1,2.2),(11.5,1.5)])
    bar=box(-0.6,0.6,-0.6,0.6,11.4,14.6)
    arms=box(-1.6,1.6,-0.6,0.6,13.0,13.8)   # proper cross: flat arms (1.6 mm ledges each side, print fine)
    return k+bar+arms
def knight():   # one continuous low-poly form: chest, neck and head share edges; ears rise from the head to points
    k=loft(PLINTH+[(1.6,2.5),(4.6,2.1)])
    def HW(pts): return M.hull_points([[sx*w,y,z] for sx in (-1,1) for y,z,w in pts])
    T0=(-0.4,7.6,1.35); B0=(2.6,7.0,1.5); POLL=(1.3,13.0,1.0); FORE=(-0.2,13.0,1.0)
    ring=[[2.1*np.cos(t+np.pi/8),2.1*np.sin(t+np.pi/8),4.6] for t in np.linspace(0,2*np.pi,8,endpoint=False)]
    chest=M.hull_points(ring+[[sx*w,y,z] for sx in (-1,1) for y,z,w in (B0,(-1.6,6.4,1.45),T0)])   # grows straight out of the stem's top edge
    neck=HW([T0,B0,(2.4,10.4,1.3),POLL,FORE])
    head=HW([T0,(-2.6,10.0,0.85),(-3.6,10.8,0.7),(-3.6,11.6,0.7),(-2.2,12.4,0.9),(-1.0,13.0,1.0),FORE])
    ears=HW([FORE,POLL,(0.6,14.5,0.55),(0.3,14.5,0.55)]) - box(-0.2,0.2,-1,3,13.4,15)   # one wedge, V-split into two ears
    return max((k+chest+neck+head+ears).decompose(),key=lambda c:c.volume()).rotate([0,0,180])
def tris(m):
    t=m.to_mesh();V=np.asarray(t.vert_properties)[:,:3];return V[np.asarray(t.tri_verts)]
def scene(parts):
    T=np.concatenate([tris(m) for m,_ in parts]);C=np.concatenate([np.tile(c,(len(tris(m)),1)) for m,c in parts]);return T,C
def tiles_on(bodyB_offset_y, rows_y0):
    lt=[];dk=[]
    for i in range(8):
        for j in range(4):
            rank=j if rows_y0==RIM else j+4
            t=tile().rotate([180,0,0]).translate([RX+P*(i+.5),rows_y0+P*(j+.5),PL])
            (lt if (i+rank)%2 else dk).append(t)
    return lt,dk


# ================= DRAWER BOX at scale SC, fit gaps kept real =================
SC=1.6; O80='/home/user/vf1-recomp/build/exports/chess/160/'
import os; os.makedirs(O80,exist_ok=True)
def sv(m,name):
    global O; o=O; O=O80; save(m,name); O=o
PEG=1.0*SC; PEGH=PEG+0.15; SEATCLR=0.12; SEATR=(3.3*SC*np.cos(np.pi/8)+SEATCLR)/np.cos(np.pi/8); SEATD=1.4   # seat: widest base + 0.25 mm, 0.8 mm deep            # piece peg radius, tile hole radius (0.15 clearance)
BHOLE=3.0; BOSS=BHOLE-0.05    # peg 1 from the 3-way test: perfect (user, 2026-12-03)
def pieceS(f): return f().scale([SC]*3)
TTH=5.8; TUBEH=3.19; THD=3.5        # tile thickness, board tube height, tile hole depth
def tileS():   # prints face up: hole in the underside (tested press fit), clean seat pocket on top
    w=8.84*SC/2
    t=box(-w,w,-w,w,0,TTH)
    t=t-M.cylinder(THD,BHOLE,BHOLE,24).translate([0,0,-0.01])                            # tested hole size, now in the square
    t=t-M.cylinder(0.41,BHOLE+0.4,BHOLE,24).translate([0,0,-0.01])                       # 0.4 mm entry chamfer (as printed)
    oct_=lambda r,z0,z1,r1=None: M.hull_points([[rr*np.cos(a+np.pi/8),rr*np.sin(a+np.pi/8),z] for z,rr in ((z0,r),(z1,r if r1 is None else r1)) for a in np.linspace(0,2*np.pi,8,endpoint=False)])
    seat=oct_(SEATR,TTH-SEATD,TTH+1)+oct_(SEATR,TTH-0.35,TTH+0.01,SEATR+0.35)          # seat + 0.35 mm lead-in chamfer
    return t-seat
def tile_on_board(x,y): return tileS().translate([x,y,Hs-TTH])
Pq=9*SC; BR=6*SC; WS=5*SC; Wb=8*Pq+2*BR; Db=Wb; PLt=7.8; FL=2.4*SC; CL=0.3
DH=2.0*SC+6.8*SC+3.1   # floor + half-sunk lying piece + ~1.2 mm headroom (measured)
Hs=FL+CL+DH+CL+PLt
def facets(Wx,Dy,Hz,cv=3.0*SC,cb=1.6*SC,ct=1.2*SC):
    def ring(i): return [(i+cv,i),(Wx-i-cv,i),(Wx-i,i+cv),(Wx-i,Dy-i-cv),(Wx-i-cv,Dy-i),(i+cv,Dy-i),(i,Dy-i-cv),(i,i+cv)]
    pts=[]
    for z,i in ((0,cb),(cb,0),(Hz-ct,0),(Hz,ct)): pts+=[[x,y,z] for x,y in ring(i)]
    return M.hull_points(pts)
shell=facets(Wb,Db,Hs)-box(WS,Wb-WS,-1,Db-WS,FL,Hs-PLt)
shell=shell-box(BR,Wb-BR,BR,Db-BR,Hs-TTH,Hs+1)
_C=[(BR+Pq*(i+.5),BR+Pq*(j+.5)) for i in range(8) for j in range(8)]
def peg_at(x,y,z0):   # solid peg: 0.6 mm fillet cone at the base (strength), 0.5 mm chamfered tip (lead-in)
    return (M.cylinder(TUBEH-0.5,BOSS,BOSS,48)+M.cylinder(0.5,BOSS,BOSS-0.5,48).translate([0,0,TUBEH-0.5])+M.cylinder(0.6,BOSS+0.6,BOSS,48)).translate([x,y,z0])
shell=shell+M.batch_boolean([peg_at(x,y,Hs-TTH-0.01) for x,y in _C],m3.OpType.Add)
dx0,dx1=WS+CL,Wb-WS-CL; dy1=Db-WS-CL; dz0=FL+CL; dz1=dz0+DH; WT=1.6*SC
drw=box(dx0,dx1,0,dy1,dz0,dz1)-box(dx0+WT,dx1-WT,2.8*SC,dy1-WT,dz0+2.0*SC,dz1+1)
drw=drw ^ facets(Wb,Db,Hs)
drw=drw-M.hull_points([[Wb/2+sx*w,y,z] for sx in (-1,1) for y in (-1,2.9*SC) for w,z in ((9*SC,dz1+0.01),(5*SC,dz1-4*SC))])
gx=[dx0+WT+(dx1-dx0-2*WT)/8*(i+.5) for i in range(8)]; gy=[2.8*SC+(dy1-WT-2.8*SC)/4*(j+.5) for j in range(4)]

# ---- shaped storage tray: 4 rows of 8, each piece lying on its side in its own hollow ----
FLOORTOP=dz0+2.0*SC; HIN=FLOORTOP+3.5*SC                       # tray surface; pieces sit half sunk
ix0,ix1=dx0+WT,dx1-WT; iy0,iy1=2.8*SC,dy1-WT
ROWS=[('B',[rook,knight,bishop,queen,king,bishop,knight,rook]),('B',[pawn]*8),('W',[pawn]*8),('W',[rook,knight,bishop,queen,king,bishop,knight,rook])]
def lying(f):
    p=pieceS(f).rotate([-90,0,0])                           # axis along +y
    b=p.bounding_box(); return p.translate([-(b[0]+b[3])/2,-(b[1]+b[4])/2,-(b[2]+b[5])/2])
STORED=[]; hollows=[]
rowpitch=(iy1-iy0)/4; colpitch=(ix1-ix0)/8
for r,(col,fs) in enumerate(ROWS):
    for c,f in enumerate(fs):
        p=lying(f); cx=ix0+colpitch*(c+.5); cy=iy0+rowpitch*(r+.5)
        b=p.bounding_box(); L=b[4]-b[1]; w=b[3]-b[0]; hh=b[5]-b[2]
        g=p.scale([(w+0.7)/w,(L+0.8)/L,(hh+0.7)/hh])         # 0.35-0.4 mm clearance all round
        g=M.hull_points(np.vstack([np.asarray(g.to_mesh().vert_properties)[:,:3]+[0,0,dz] for dz in (0,8)]))  # open to the top
        hollows.append(g.translate([cx,cy,HIN])); STORED.append((col,p.translate([cx,cy,HIN])))
insert=box(ix0,ix1,iy0,iy1,FLOORTOP-0.01,HIN)
drw=drw+(insert-M.batch_boolean(hollows,m3.OpType.Add))
drw=drw-M.batch_boolean([h for h in hollows],m3.OpType.Add) ^ box(ix0,ix1,iy0,iy1,FLOORTOP,99) if False else drw
for sx,sgn in ((dx0,-1),(dx1,1)):
    for zz in ((dz0+dz1)/2,):
        drw=drw+M.sphere(0.55,20).translate([sx,dy1-5,zz])          # sticks out 0.55: 0.25 past the 0.3 gap
        shell=shell-M.sphere(0.75,20).translate([sx,dy1-5,zz])      # dimple 0.45 into the wall
back=[rook,knight,bishop,queen,king,bishop,knight,rook]
SET=[pieceS(f) for f in back]+[pieceS(pawn) for _ in range(8)]
TL=grid([tileS()]*32,8,9*SC+1.0)
PCH=13.0; PY0=4*(9*SC+1.0)+4
PC=M.batch_boolean([p.translate([(k%8)*PCH,(k//8)*PCH+PY0,0]) for k,p in enumerate(SET)],m3.OpType.Add)
_n=len((TL+PC).decompose()); assert _n==48, ('parts touching', _n)
sv(TL+PC,'white_tiles_and_pieces_160.stl'); sv(TL+PC,'black_tiles_and_pieces_160.stl')
sv(TL,'tiles_32_160.stl'); sv(PC.translate([0,-PY0,0]),'pieces_16_160.stl')
sv(drw,'box_drawer_160.stl')
# ---- split case: LID carries the board (prints face down = no layer lines on top), BASE has the drawer opening ----
JZ=Hs-PLt                                     # joint: underside of the board plate
lid=shell ^ box(-1,Wb+1,-1,Db+1,JZ,Hs+1)
base=shell ^ box(-1,Wb+1,-1,Db+1,-1,JZ)
PEGS=[(WS/2,Db*0.25),(WS/2,Db*0.70),(Wb-WS/2,Db*0.25),(Wb-WS/2,Db*0.70),(Wb*0.33,Db-WS/2),(Wb*0.67,Db-WS/2)]
PEGL=4.0; PEGHOLE=4.6; JPR=2.2; JHR=JPR+0.15   # lid joint: slimmer peg, looser hole (the tile-size fit split the 1 mm wall)
base=base+M.batch_boolean([(M.cylinder(PEGL-0.6,JPR,JPR,48)+M.cylinder(0.6,JPR,JPR-0.5,48).translate([0,0,PEGL-0.6])).translate([x,y,JZ]) for x,y in PEGS],m3.OpType.Add)      # pegs up from the base walls (tile-tube size)
lid=lid-M.batch_boolean([M.cylinder(PEGHOLE,JHR,JHR,24).translate([x,y,JZ-0.01]) for x,y in PEGS],m3.OpType.Add)  # tested hole, in the lid underside
# ---- slip-on cover: faceted cap over the top 8 mm, 4 click bumps into dimples in the lid sides ----
CW=2.0; CG=0.3; CDROP=8.0; CAIR=3.0; CTOP=2.0; CZB=Hs-4.0
cov=facets(Wb+2*(CW+CG),Db+2*(CW+CG),CDROP+CAIR+CTOP).translate([-(CW+CG),-(CW+CG),Hs-CDROP]) - facets(Wb+2*CG,Db+2*CG,CDROP+CAIR+0.01,cb=0.0,ct=0.0).translate([-CG,-CG,Hs-CDROP-0.01])   # straight inner walls (no bevel pinching the opening)
CB=[(Wb/2,-CG),(Wb/2,Db+CG),(-CG,Db/2),(Wb+CG,Db/2)]
FLAPD=6.0; FX0,FX1=Wb*0.2,Wb*0.8   # front flap: hangs over the drawer face so it can't slide out with the cover on
flap=box(FX0,FX1,-(CW+CG),-CG,Hs-CDROP-FLAPD,Hs-CDROP+3.0)
flap=flap-M.hull_points([[x,y,z] for x in (FX0-1,FX1+1) for y,z in ((-CG+0.01,Hs-CDROP-FLAPD-0.01),(-CG-0.8,Hs-CDROP-FLAPD-0.01),(-CG+0.01,Hs-CDROP-FLAPD+0.8))])   # 0.8 mm lead-in on the inner bottom edge
cov=cov+flap
cov=cov+M.batch_boolean([M.sphere(0.55,24).translate([x,y,CZB]) for x,y in CB],m3.OpType.Add)
lid=lid-M.batch_boolean([M.sphere(0.75,24).translate([min(max(x,0),Wb),min(max(y,0),Db),CZB]) for x,y in CB],m3.OpType.Add)
sv(cov.rotate([180,0,0]).translate([0,Db,Hs+CAIR+CTOP]),'box_cover_160.stl')   # prints top-down on the plate
sv(lid.translate([0,0,-JZ]),'box_lid_160.stl')      # prints face UP: border is a top surface, ironed
sv(base,'box_base_160.stl')
def peg_r(r,x,y,z0):
    return (M.cylinder(TUBEH-0.5,r,r,48)+M.cylinder(0.5,r,r-0.5,48).translate([0,0,TUBEH-0.5])+M.cylinder(0.6,r+0.6,r,48)).translate([x,y,z0])
SIZES=(3.0-0.05,3.0-0.075,3.0-0.10)       # pegs 1/2/3: 0.05, 0.075, 0.10 mm smaller radius than the square's hole
strip=box(0,3*18+4,0,16,0,2.0)
for k,r in enumerate(SIZES):
    strip=strip+peg_r(r,11+18*k,8,1.99)
    strip=strip-M.batch_boolean([box(11+18*k-3+2.2*j,11+18*k-2+2.2*j,-1,1.0,1.2,3) for j in range(k+1)],m3.OpType.Add)   # 1/2/3 notches in front of each peg
PT=strip; assert len(PT.decompose())==1
sv(PT,'peg_test_160.stl')
HS=12.0     # hole spacing in the test strip
ft=box(0,3*HS+4,0,14,0,PLt)-M.batch_boolean([M.cylinder(2.4*SC,r,r,24).translate([2+HS/2+HS*i,7,PLt-2.4*SC]) for i,r in enumerate((BHOLE-0.05,BHOLE,BHOLE+0.05))],m3.OpType.Add)
tt=tileS(); tb=tt.bounding_box()
parts=[ft, tt.translate([-tb[0]+0,-tb[4]-6,0]), pieceS(pawn).translate([22,-13,0]), pieceS(king).translate([34,-13,0])]
for i in range(len(parts)):
    for j in range(i):
        assert (parts[i]^parts[j]).volume()<1e-6, ('overlap',i,j)
FT=M.batch_boolean(parts,m3.OpType.Add)
sv(FT,'fit_test_160.stl')
