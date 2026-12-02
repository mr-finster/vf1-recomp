exec(open(''+__import__('os').path.dirname(__import__('os').path.abspath(__file__))+'/chessbox160.py').read().replace("def sv(m,name):","def sv(m,name):\n    return"))
import sys; sys.path.insert(0,''+__import__('os').path.dirname(__import__('os').path.abspath(__file__))+'')
from render_multi import render
from PIL import Image, ImageDraw, ImageFont
R='/home/user/vf1-recomp/build/exports/chess/160/show_card/'; import os; os.makedirs(R,exist_ok=True)
def tr(m):
    t=m.to_mesh();V=np.asarray(t.vert_properties)[:,:3];return V[np.asarray(t.tri_verts)]
def scene(parts):
    return np.concatenate([tr(m) for m,_ in parts]),np.concatenate([np.tile(c,(len(tr(m)),1)) for m,c in parts])
CASE=(46,46,52); LT=(236,232,222); DK=(70,70,76); WP=(244,241,232); BP=(34,34,38)
lt=[];dk=[]
for i in range(8):
    for j in range(8):
        t=tile_on_board(BR+Pq*(i+.5),BR+Pq*(j+.5)); (lt if (i+j)%2 else dk).append(t)
LTm=M.batch_boolean(lt,m3.OpType.Add); DTm=M.batch_boolean(dk,m3.OpType.Add)
FN={'p':pawn,'r':rook,'n':knight,'b':bishop,'q':queen,'k':king}
cache={}
card=box(Wb+10,Wb+10+90,8,8+55,0,0.4)   # standard business card, 90 x 55 mm
def P(c):
    if c not in cache: cache[c]=pieceS(FN[c])
    return cache[c]
def board_from(fen):
    w=[];b=[]
    for r,row in enumerate(fen.split('/')):
        j=7-r; i=0
        for ch in row:
            if ch.isdigit(): i+=int(ch); continue
            p=P(ch.lower())
            if ch.islower(): p=p.rotate([0,0,180])
            p=p.translate([BR+Pq*(i+.5),BR+Pq*(j+.5),Hs-SEATD])
            (w if ch.isupper() else b).append(p); i+=1
    return (M.batch_boolean(w,m3.OpType.Add) if w else None),(M.batch_boolean(b,m3.OpType.Add) if b else None)
def shot(fen,name,y,p,drawer=0.0,res=1400):
    w,b=board_from(fen) if fen else (None,None)
    parts=[(card,(250,250,248)),(base,CASE),(lid,CASE),(LTm,LT),(DTm,DK),(drw.translate([0,-drawer,0]),CASE)]
    if w: parts.append((w,WP))
    if b: parts.append((b,BP))
    T,C=scene(parts); render(T,R+name,yaw=y,pitch=p,cols=C,res=res,bg=(196,178,150),light=(-0.5,-0.55,0.66))
    return R+name
shots=[
 ('Setup, from white','rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR',0.35,0.55,0),
 ('Setup, low angle','rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR',-0.6,0.28,0),
 ('Opening','r1bqkb1r/pppp1ppp/2n2n2/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R',0.9,0.5,0),
 ('Middlegame','r2q1rk1/pp2bppp/2n1bn2/3p4/3P4/2NBBN2/PP3PPP/R2Q1RK1',-0.35,0.62,0),
 ('Endgame','8/5pk1/6p1/3R4/1p6/1P4P1/r4PK1/8',2.6,0.45,0),
 ('Packed away','',0.4,0.45,40),
]
names=[]
for k,(t,f,y,p,d) in enumerate(shots): names.append((t,shot(f,f's{k}.png',y,p,d)))
fb=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',34)
S2=Image.new('RGB',(2400,1700),(250,248,244))
for k,(t,f) in enumerate(names):
    im=Image.open(f).resize((800,800)); c=Image.new('RGB',(800,850),(250,248,244)); c.paste(im,(0,50)); ImageDraw.Draw(c).text((20,8),t,fill=(30,30,30),font=fb)
    S2.paste(c,((k%3)*800,(k//3)*850))
S2.save(R+'showcase.png')
