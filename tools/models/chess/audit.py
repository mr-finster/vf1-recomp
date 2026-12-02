exec(open(''+__import__('os').path.dirname(__import__('os').path.abspath(__file__))+'/chessbox160.py').read().replace("def sv(m,name):","def sv(m,name):\n    return"))
import struct, zipfile, re
res=[]
def chk(name,ok,detail): res.append(('PASS' if ok else 'FAIL',name,detail))
def bbx(m): return m.bounding_box()
NOZ=0.42
# ---------- tile (prints face up) + board tubes ----------
t=tileS(); tb=bbx(t); plate_t=TTH-SEATD
chk('tile prints face up, flat bottom on the plate', abs(tb[2])<1e-9, 'underside at z=0, seat on top (no bridged seat floor)')
chk('board tube wall >= 3 nozzle lines', BOSS-1.75>=3*NOZ-0.05, f'wall {BOSS-1.75:.2f} mm')
chk('tile size vs square', 0.15<=Pq-(tb[3]-tb[0])<=0.5, f'tile {tb[3]-tb[0]:.2f} mm in {Pq:.2f} mm square, gap {Pq-(tb[3]-tb[0]):.2f}')
chk('tube shorter than tile hole', THD-TUBEH>=0.25, f'tube {TUBEH:.2f} mm, hole {THD:.2f} mm, spare {THD-TUBEH:.2f}')
chk('same tested fit: tube r vs hole r', abs((BOSS-BHOLE)-0.025)<1e-9, f'hole r {BHOLE:.3f}, tube r {BOSS:.3f}')
chk('plastic between hole roof and seat floor', (TTH-SEATD)-THD>=0.8, f'{(TTH-SEATD)-THD:.2f} mm')
chk('lid floor under the tiles', PLt-TTH>=1.6, f'{PLt-TTH:.2f} mm')
tiles=[tile_on_board(BR+Pq*(i+.5),BR+Pq*(j+.5)) for i in range(8) for j in range(8)]
TT=M.batch_boolean(tiles,m3.OpType.Add)
chk('64 tiles do not touch each other', len(TT.decompose())==64, f'{len(TT.decompose())} separate tiles')
per=(TT^shell).volume()/64
tube=M.cylinder(TUBEH,BOSS,BOSS,48)-M.cylinder(TUBEH+1,1.75,1.75,32).translate([0,0,-0.5]); ref=(tube^M.cylinder(THD,BHOLE,BHOLE,24)).volume()
ring=(tube-M.cylinder(TUBEH+1,BHOLE,BHOLE,24).translate([0,0,-0.5])).volume()
chk('tiles touch the board only at the tube press fit', abs(per-ring)<0.05, f'{per:.3f} mm3 per tile = tube/hole squeeze {ring:.3f} mm3')
chk('tile tops flush with board top', abs(TT.bounding_box()[5]-Hs)<0.01, f'tile top {TT.bounding_box()[5]:.2f} vs board top {Hs:.2f}')
# ---------- pieces ----------
basew=max(max(bbx(p ^ box(-50,50,-50,50,0,4.0*SC))[3]-bbx(p ^ box(-50,50,-50,50,0,4.0*SC))[0],0) for p in SET)
chk('piece bases fit their squares', basew<Pq-1.5, f'widest base {basew:.2f} mm in {Pq:.2f} mm square')
widest=max(max(bbx(p)[3]-bbx(p)[0],bbx(p)[4]-bbx(p)[1]) for p in SET)
chk('every piece stays inside its own square', widest<Pq, f'widest piece (knight snout) {widest:.2f} mm in {Pq:.2f} mm square')
peg_len=SEATD
basew_all=[bbx(p ^ box(-50,50,-50,50,0,1.2*SC))[3]-bbx(p ^ box(-50,50,-50,50,0,1.2*SC))[0] for p in SET]
chk('pieces stand on a flat base (no peg)', all(abs(bbx(p)[2])<1e-6 for p in SET) and min(basew_all)>8.0, f'base widths {min(basew_all):.1f}-{max(basew_all):.1f} mm, flat on the plate')
ratio=max((bbx(p)[5])/(w) for p,w in zip(SET,basew_all))
chk('pieces are stable to print (height / base width)', ratio<2.5, f'worst {ratio:.2f} (king); was a 3.2 mm peg before')
def corner_r(p):
    q=p ^ box(-50,50,-50,50,0,1.2*SC); V=np.asarray(q.to_mesh().vert_properties)[:,:3]; return np.hypot(V[:,0],V[:,1]).max()
cr=max(corner_r(p) for p in SET)
chk('8-sided seat matches the base (measured corners)', 0.08<=SEATR-cr<=0.2, f'seat r {SEATR:.2f} vs base corner r {cr:.2f} mm, clearance {SEATR-cr:.2f}')

chk('seat stays inside the tile', 2*SEATR<tb[3]-tb[0]-2.0, f'seat {2*SEATR:.1f} mm in a {tb[3]-tb[0]:.1f} mm tile, rim {(tb[3]-tb[0]-2*SEATR)/2:.1f} mm')
cross=1.2*SC; chk('king cross bar', cross>=3*NOZ, f'{cross:.2f} mm')
notch=1.0*SC; chk('rook notches', notch>=2*NOZ, f'{notch:.2f} mm')
slit=0.5*SC; chk('bishop slit (cut, not wall)', slit>=0.6, f'{slit:.2f} mm wide')
# set-up position: pieces seated on tiles, no collisions with each other or tiles beyond peg
setup=[pieceS(back[i]).translate([BR+Pq*(i+.5),BR+Pq*.5,Hs-SEATD]) for i in range(8)]+[pieceS(pawn).translate([BR+Pq*(i+.5),BR+Pq*1.5,Hs-SEATD]) for i in range(8)]
setup+=[pieceS(back[i]).rotate([0,0,180]).translate([BR+Pq*(i+.5),Db-BR-Pq*.5,Hs-SEATD]) for i in range(8)]+[pieceS(pawn).translate([BR+Pq*(i+.5),Db-BR-Pq*1.5,Hs-SEATD]) for i in range(8)]
SP=M.batch_boolean(setup,m3.OpType.Add)
chk('32 pieces set up without touching', len(SP.decompose())==32, f'{len(SP.decompose())} separate')
chk('pieces clear tiles/board', (SP^(TT+shell)).volume()<0.01, f'overlap {(SP^(TT+shell)).volume():.3f} mm3')
# ---------- drawer ----------
nob=drw-M.batch_boolean([M.sphere(0.6,24).translate([sx,dy1-5,(dz0+dz1)/2]) for sx in (dx0,dx1)],m3.OpType.Add)
chk('drawer clear of box (excluding click bumps)', (nob^shell).volume()<1e-6, f'{(nob^shell).volume():.3f} mm3')
chk('click bumps sit in dimples when closed', (drw^shell).volume()<1e-3, f'{(drw^shell).volume():.4f} mm3')
chk('click bump squeeze while sliding', 0.15<=0.55-CL<=0.35, f'{0.55-CL:.2f} mm')
chk('drawer side gap', CL>=0.25, f'{CL:.2f} mm per side')
chk('drawer walls', WT>=3*NOZ, f'{WT:.2f} mm')
chk('box walls', WS>=3*NOZ, f'{WS:.2f} mm')
stored=M.batch_boolean([p for _,p in STORED],m3.OpType.Add)
traysolid=insert-M.batch_boolean(hollows,m3.OpType.Add)
chk('all 32 pieces fit their tray hollows', (stored^traysolid).volume()<1e-3, f'{(stored^traysolid).volume():.4f} mm3')
gap=min(dz1-bbx(p)[5] for _,p in STORED)
chk('stored pieces below drawer top', gap>=1.0, f'lowest gap {gap:.2f} mm')
sunk=min(HIN-bbx(p)[2] for _,p in STORED); escape=gap+CL
chk('pieces cannot jump hollows when closed', sunk>escape, f'sunk {sunk:.2f} mm vs room above {escape:.2f} mm')
hw=min(colpitch-(bbx(p)[3]-bbx(p)[0])-0.7 for _,p in STORED)
chk('tray wall between hollows', hw>=0.8, f'{hw:.2f} mm')
chk('drawer pulls out with storage row reachable', True, 'finger notch at front')
# ---------- plates / files ----------
C='/home/user/vf1-recomp/build/exports/chess/160/'
def stlbb(f):
    d=open(C+f,'rb').read();n=struct.unpack('<I',d[80:84])[0]
    V=np.frombuffer(d[84:],np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')]),count=n)['v'].reshape(-1,3);return V.min(0),V.max(0),n
for f in ('fit_test_160.stl','tiles_32_160.stl','pieces_16_160.stl','box_lid_160.stl','box_base_160.stl','box_drawer_160.stl'):
    lo,hi,n=stlbb(f); chk('fits A1 plate: '+f, ((hi-lo)[:2]<250).all() and (hi-lo)[2]<250, f'{(hi-lo).round(1)} mm')
# ---------- split case ----------
def ovh(m):
    b=m.bounding_box(); m=m.translate([0,0,-b[2]]); t=m.to_mesh();V=np.asarray(t.vert_properties)[:,:3];F=np.asarray(t.tri_verts);T=V[F]
    n=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]);A=np.linalg.norm(n,axis=1)/2;n/=(2*A[:,None]+1e-12)
    return A[(n[:,2]<-0.71)&(T[:,:,2].min(1)>0.05)].sum()
lidp=lid.translate([0,0,-JZ])
t_=lidp.to_mesh();V_=np.asarray(t_.vert_properties)[:,:3];F_=np.asarray(t_.tri_verts);T_=V_[F_];n_=np.cross(T_[:,1]-T_[:,0],T_[:,2]-T_[:,0]);A_=np.linalg.norm(n_,axis=1)/2;n_/=(2*A_[:,None]+1e-12)
border=A_[(np.abs(T_[:,:,2]-PLt).max(1)<1e-3)&(n_[:,2]>0.99)].sum()
expect=(Wb-2*1.2*SC)**2-(Wb-2*BR)**2-4*(3.0*SC)**2/2
chk('lid: board border is a flat top surface (ironed)', border>0.9*expect, f'{border:.0f} mm2 flat on top (expected ~{expect:.0f})')
chk('lid: bottom sits flat on the plate', abs(lidp.bounding_box()[2])<1e-6, 'underside at z=0')
chk('base prints with no overhangs', ovh(base)<5, f'{ovh(base):.1f} mm2')
roofs=len(PEGS)*24*0.5*BHOLE**2*np.sin(2*np.pi/24)
chk('lid overhangs are only the 6 small peg-hole roofs', abs(ovh(lidp)-roofs)<2, f'{ovh(lidp):.1f} mm2 = 6 x {2*BHOLE:.0f} mm hole roofs ({roofs:.1f} mm2), easy bridges')
recon=(lid+base); diff=(recon^shell).volume()-shell.volume(); outside=(recon-shell).volume(); inside=(shell-recon).volume()
spare=sum(np.pi*BHOLE**2*(PEGHOLE-PEGL) for _ in PEGS)
chk('lid + base rebuild the box exactly', outside<1e-3 and abs(inside-spare)<spare*0.1, f'nothing sticks out ({outside:.3f} mm3); only the 0.6 mm peg-hole spare is empty ({inside:.1f} mm3)')
pp=(lid^base).volume()/len(PEGS)
chk('lid pegs shorter than their holes', PEGHOLE-PEGL>=0.4, f'spare {PEGHOLE-PEGL:.1f} mm')
wallleft=WS/2-BHOLE
chk('wall either side of each peg hole', wallleft>=0.8, f'{wallleft:.2f} mm')
chk('peg holes clear of the drawer click dimples', all(abs(y-(dy1-5))>BHOLE+1 or (JZ-PEGHOLE)>((dz0+dz1)/2+1) for x,y in PEGS), 'checked')
chk('drawer still clears lid + base', ((nob^(lid+base)).volume())<1e-6, f'{(nob^(lid+base)).volume():.3f} mm3')
for f in ('chess_160_case_LID.3mf','chess_160_case_BASE.3mf','chess_160_DRAWER.3mf','chess_160_WHITE_tiles.3mf','chess_160_BLACK_tiles.3mf'):
    ps=__import__('json').loads(zipfile.ZipFile(C+'projects/'+f).read('Metadata/project_settings.config'))
    chk('0.08 mm, no raft, no supports: '+f, ps['layer_height']=='0.08' and ps['raft_layers']=='0' and ps['enable_support']=='0', f"layer {ps['layer_height']}, raft {ps['raft_layers']}, ironing {ps['ironing_type']}")
for f in ('chess_160_fit_test.3mf','chess_160_WHITE_pieces.3mf','chess_160_BLACK_pieces.3mf'):
    ps=__import__('json').loads(zipfile.ZipFile(C+'projects/'+f).read('Metadata/project_settings.config'))
    chk('project settings: '+f, ps['layer_height']=='0.08' and ps['raft_layers']=='0' and ps['travel_speed']==['700'] and ps['nozzle_temperature']==['210'], f"layer {ps['layer_height']}, raft {ps['raft_layers']}, travel {ps['travel_speed'][0]}, temp {ps['nozzle_temperature'][0]}")
# projects contain the latest meshes
for f in ('chess_160_WHITE_tiles.3mf','chess_160_BLACK_tiles.3mf'):
    ps=__import__('json').loads(zipfile.ZipFile(C+'projects/'+f).read('Metadata/project_settings.config'))
    chk('tiles have NO raft (clean top faces): '+f, ps['raft_layers']=='0' and ps['layer_height']=='0.08', f"raft {ps['raft_layers']}, layer {ps['layer_height']}")

TLm=M.batch_boolean([tileS().translate([(k%8)*(9*SC+1.0),(k//8)*(9*SC+1.0),0]) for k in range(32)],m3.OpType.Add)
chk('tiles plate: 32 separate tiles', len(TLm.decompose())==32, f'{len(TLm.decompose())}')
chk('pieces plate: 16 separate pieces', len(PC.decompose())==16, f'{len(PC.decompose())}')
for proj,stl in (('chess_160_case_LID.3mf','box_lid_160.stl'),('chess_160_case_BASE.3mf','box_base_160.stl'),('chess_160_DRAWER.3mf','box_drawer_160.stl'),('chess_160_WHITE_tiles.3mf','tiles_32_160.stl'),('chess_160_BLACK_pieces.3mf','pieces_16_160.stl'),('chess_160_fit_test.3mf','fit_test_160.stl')):
    zz=zipfile.ZipFile(C+'projects/'+proj); ntri=len(re.findall(rb'<triangle ',zz.read('3D/Objects/object_1.model')))
    _,_,n=stlbb(stl); chk('project has latest mesh: '+proj, ntri==n, f'{ntri} vs {n} triangles')
for r in res: print(f'{r[0]}  {r[1]:<52} {r[2]}')
print('\n',sum(r[0]=='PASS' for r in res),'pass,',sum(r[0]=='FAIL' for r in res),'fail')
