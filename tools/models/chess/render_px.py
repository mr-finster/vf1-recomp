#!/usr/bin/env python3
# High-res RGB flat-shaded renderer for multiple STL parts, each with its own
# colour, translation (explode) and rotation-about-a-pivot (articulation demo).
# numpy + stdlib only.
import struct, zlib, numpy as np

RES = 1000

def load_stl(path):
    with open(path, "rb") as f:
        f.read(80); n, = struct.unpack("<I", f.read(4)); T = []
        for _ in range(n):
            f.read(12); T.append([struct.unpack("<3f", f.read(12)) for _ in range(3)]); f.read(2)
    return np.array(T, float).reshape(-1, 3, 3)

def rot_axis(ax, ang):
    ax = ax / (np.linalg.norm(ax) or 1); c, s = np.cos(ang), np.sin(ang)
    x, y, z = ax
    return np.array([[c+x*x*(1-c), x*y*(1-c)-z*s, x*z*(1-c)+y*s],
                     [y*x*(1-c)+z*s, c+y*y*(1-c), y*z*(1-c)-x*s],
                     [z*x*(1-c)-y*s, z*y*(1-c)+x*s, c+z*z*(1-c)]])

def render(parts, out, yaw=0.0, pitch=0.0, bg=(18, 20, 26), res=RES, frame=None):
    """parts: list of (tris Nx3x3, rgb). Camera looks along -Y; Z up."""
    Ry = np.array([[np.cos(yaw), -np.sin(yaw), 0], [np.sin(yaw), np.cos(yaw), 0], [0, 0, 1.0]])
    Rx = np.array([[1, 0, 0], [0, np.cos(pitch), -np.sin(pitch)], [0, np.sin(pitch), np.cos(pitch)]])
    R = Rx @ Ry
    allp = np.vstack([t.reshape(-1, 3) @ R.T for t, _ in parts])
    if frame:
        span, cx, cz = frame
    else:
        span = max(np.ptp(allp[:, 0]), np.ptp(allp[:, 2])) * 1.15
        cx, cz = (allp[:, 0].min()+allp[:, 0].max())/2, (allp[:, 2].min()+allp[:, 2].max())/2
    light = np.array([-0.35, -0.55, 0.76]); light /= np.linalg.norm(light)
    W = H = res
    img = np.zeros((H, W, 3), np.float32); img[:] = bg
    zb = np.full((H, W), 1e9, np.float32)
    for tris, rgb in parts:
        rgb = np.array(rgb, float)
        TR = tris @ R.T
        for tri in TR:
            nrm = np.cross(tri[1]-tri[0], tri[2]-tri[0]); L = np.linalg.norm(nrm)
            if L == 0: continue
            nrm /= L
            lit = 0.25 + 0.75 * max(0.0, abs(float(np.dot(nrm, light))))
            col = rgb * lit
            X = (tri[:, 0]-cx)/span*W + W/2
            Y = H/2 - (tri[:, 2]-cz)/span*H
            dv = tri[:, 1]
            minx, maxx = int(max(0, np.floor(X.min()))), int(min(W-1, np.ceil(X.max())))
            miny, maxy = int(max(0, np.floor(Y.min()))), int(min(H-1, np.ceil(Y.max())))
            if maxx < minx or maxy < miny: continue
            x0, y0 = X[0], Y[0]; x1, y1 = X[1], Y[1]; x2, y2 = X[2], Y[2]
            den = (y1-y2)*(x0-x2) + (x2-x1)*(y0-y2)
            if abs(den) < 1e-9: continue
            ys, xs = np.mgrid[miny:maxy+1, minx:maxx+1]
            a = ((y1-y2)*(xs-x2) + (x2-x1)*(ys-y2))/den
            b = ((y2-y0)*(xs-x2) + (x0-x2)*(ys-y2))/den
            m = (a >= 0) & (b >= 0) & (a+b <= 1)
            sub = zb[miny:maxy+1, minx:maxx+1]
            dpx = a*dv[0] + b*dv[1] + (1-a-b)*dv[2]
            dr = m & (dpx < sub); sub[dr] = dpx[dr]
            img[miny:maxy+1, minx:maxx+1][dr] = col
    arr = img.clip(0, 255).astype(np.uint8)
    raw = b"".join(b"\x00" + arr[y].tobytes() for y in range(H))
    def ch(t, dd): return struct.pack(">I", len(dd))+t+dd+struct.pack(">I", zlib.crc32(t+dd) & 0xffffffff)
    open(out, "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(raw, 6)) + ch(b"IEND", b""))
    print(f"-> {out}")
