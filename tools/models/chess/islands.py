exec(open(''+__import__('os').path.dirname(__import__('os').path.abspath(__file__))+'/chessbox160.py').read().replace("def sv(m,name):","def sv(m,name):\n    return"))
def islands(m,lh=0.08):
    b=m.bounding_box(); prev=None; out=[]
    for z in np.arange(b[2]+lh/2,b[5],lh):
        cs=m.slice(z)
        if prev is not None:
            for poly in cs.decompose():
                if (poly ^ prev.offset(0.0,m3.JoinType.Square) if False else poly ^ prev).area()<1e-3 and poly.area()>0.01:
                    out.append((round(z,2),round(poly.area(),2),[round(v,1) for v in poly.bounds()]))
        prev=cs
    return out
for nm,f in (('king',king),('queen',queen),('rook',rook),('bishop',bishop),('knight',knight),('pawn',pawn)):
    isl=islands(pieceS(f)); print(nm, 'islands:', isl[:6] if isl else 'none')
t=tileS(); print('tile islands:', islands(t)[:4] or 'none')
