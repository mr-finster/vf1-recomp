#!/usr/bin/env python3
"""A diorama floor for a pair of statues, cut from a stage's real floor.

Reads a VF_DUMP_STAGES log (every stage model a run drew, with the frame it first
showed), keeps one stage's models (--frame), rasterises their top surfaces into a
height map at the statues' scale, crops a patch the size of the plate, makes it a
solid and cuts octagonal pockets the statue bases drop into.

  stage_base.py stages.json OUT.stl --frame 15113 --scale 0.7
"""
import argparse, json, numpy as np, manifold3d as m3


def heightmap(parts, mm_per_unit, res_mm, x0, x1, y0, y1):
    """max top-surface height (mm) on a grid over [x0,x1] x [y0,y1] (mm, game x and z)."""
    xs = np.arange(x0, x1 + 1e-9, res_mm); ys = np.arange(y0, y1 + 1e-9, res_mm)
    H = np.full((len(ys), len(xs)), np.nan)
    for d in parts:
        p = np.array(d["p"]); M = np.array(d["m"]).reshape(4, 3)
        w = (p @ M[:3] + M[3]) * mm_per_unit
        for q in d["q"]:
            a, b, c, e = w[q[:4]]
            for t in ((a, b, c), (a, c, e)):
                t = np.array(t); x, y, z = t[:, 0], t[:, 2], t[:, 1]
                i0 = max(0, int(np.floor((x.min() - x0) / res_mm))); i1 = min(len(xs) - 1, int(np.ceil((x.max() - x0) / res_mm)))
                j0 = max(0, int(np.floor((y.min() - y0) / res_mm))); j1 = min(len(ys) - 1, int(np.ceil((y.max() - y0) / res_mm)))
                if i1 < i0 or j1 < j0: continue
                den = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
                if abs(den) < 1e-9: continue
                X, Y = np.meshgrid(xs[i0:i1 + 1], ys[j0:j1 + 1])
                l0 = ((y[1] - y[2]) * (X - x[2]) + (x[2] - x[1]) * (Y - y[2])) / den
                l1 = ((y[2] - y[0]) * (X - x[2]) + (x[0] - x[2]) * (Y - y[2])) / den
                l2 = 1 - l0 - l1
                m = (l0 >= -1e-6) & (l1 >= -1e-6) & (l2 >= -1e-6)
                Z = l0 * z[0] + l1 * z[1] + l2 * z[2]
                sub = H[j0:j1 + 1, i0:i1 + 1]
                up = m & (np.isnan(sub) | (Z > sub)); sub[up] = Z[up]
    return xs, ys, H


def slab(xs, ys, top):
    """a watertight solid: the height field on top, flat bottom at z=0, walls round the edge."""
    ny, nx = top.shape
    idx = lambda j, i, k: (j * nx + i) * 2 + k                     # k 0 top, 1 bottom
    X, Y = np.meshgrid(xs - xs[0], ys - ys[0])
    V = np.zeros((ny * nx * 2, 3), np.float32)
    V[0::2] = np.c_[X.ravel(), Y.ravel(), top.ravel()]
    V[1::2] = np.c_[X.ravel(), Y.ravel(), np.zeros(nx * ny)]
    J, I = np.meshgrid(np.arange(ny - 1), np.arange(nx - 1), indexing="ij"); J = J.ravel(); I = I.ravel()
    a, b, c, d = idx(J, I, 0), idx(J, I + 1, 0), idx(J + 1, I + 1, 0), idx(J + 1, I, 0)
    F = [np.c_[a, b, c], np.c_[a, c, d]]                              # top, facing up
    a, b, c, d = a + 1, b + 1, c + 1, d + 1
    F += [np.c_[a, c, b], np.c_[a, d, c]]                             # bottom, facing down
    ring = [(0, i) for i in range(nx)] + [(j, nx - 1) for j in range(1, ny)] + \
           [(ny - 1, i) for i in range(nx - 2, -1, -1)] + [(j, 0) for j in range(ny - 2, 0, -1)]
    for (j0, i0), (j1, i1) in zip(ring, ring[1:] + ring[:1]):         # walls, counter-clockwise from above
        t0, t1, b0, b1 = idx(j0, i0, 0), idx(j1, i1, 0), idx(j0, i0, 1), idx(j1, i1, 1)
        F += [np.array([[t0, b0, b1]]), np.array([[t0, b1, t1]])]
    F = np.vstack(F).astype(np.uint32)
    return m3.Manifold(m3.Mesh(vert_properties=V, tri_verts=F))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("stages"); ap.add_argument("out")
    ap.add_argument("--frame", type=int, required=True, help="the stage's first frame in the log")
    ap.add_argument("--scale", type=float, default=0.7, help="the statues' print scale (they're 100 mm per unit at 1)")
    ap.add_argument("--size", type=float, nargs=2, default=[230, 125], help="platform, mm")
    ap.add_argument("--centre", type=float, nargs=2, default=[0, 0], help="patch centre on the stage, game units")
    ap.add_argument("--under", type=float, default=3.0, help="solid under the lowest stone, mm")
    ap.add_argument("--base-across", type=float, default=120, help="statue base across flats at scale 1, mm")
    ap.add_argument("--clear", type=float, default=0.3, help="pocket clearance per side, mm")
    ap.add_argument("--pocket-wall", type=float, default=1.2, help="pocket floor this far under its lowest stone, mm")
    ap.add_argument("--gap", type=float, default=14, help="between the two pockets, mm")
    ap.add_argument("--res", type=float, default=0.3)
    ap.add_argument("--bounds", type=float, nargs=4, help="x0 x1 z0 z1, game units: shrink this part of the floor to --size (not true scale)")
    ap.add_argument("--relief", type=float, default=1.0, help="stone height multiplier")
    ap.add_argument("--flush", action="store_true", help="pockets exactly a base deep, so the bases sit flush with the stone")
    ap.add_argument("--terrace", type=float, nargs=2, help="TOP GROOVE as fractions of the stone height: flat stone tops and an even groove floor (with --vector)")
    ap.add_argument("--vector", action="store_true", help="build from the floor's polygons (sharp edges), not the sampled grid")
    a = ap.parse_args()

    parts = [json.loads(l) for l in open(a.stages)]
    parts = [d for d in parts if d["frame"] == a.frame]
    mpu = 100 * a.scale
    W, D = a.size
    if a.bounds:
        x0, x1, z0, z1 = a.bounds
        mpu = min(W / (x1 - x0), D / (z1 - z0))
        W, D = (x1 - x0) * mpu, (z1 - z0) * mpu
        cx, cy = (x0 + x1) / 2 * mpu, (z0 + z1) / 2 * mpu
        print(f"floor at {mpu:.1f} mm per unit ({mpu / (100 * a.scale):.0%} of the statues' scale)")
    else:
        cx, cy = a.centre[0] * mpu, a.centre[1] * mpu
        # the stage's z runs away from the camera; centre the patch on the floor's middle by default
        allz = np.vstack([(np.array(d["p"]) @ np.array(d["m"]).reshape(4, 3)[:3] + np.array(d["m"]).reshape(4, 3)[3]) for d in parts])
        cy += (allz[:, 2].min() + allz[:, 2].max()) / 2 * mpu
    xs, ys, H = heightmap(parts, mpu, a.res, cx - W / 2, cx + W / 2, cy - D / 2, cy + D / 2)
    H = H * a.relief
    if np.isnan(H).any(): raise SystemExit(f"patch runs off the floor ({np.isnan(H).mean():.0%} empty): smaller --size or move --centre")
    top = H - H.min() + a.under
    print(f"stone relief {H.max() - H.min():.2f} mm; slab {top.min():.1f}-{top.max():.1f} mm thick")
    if a.vector:
        # the floor's own polygons, not a sampled grid: each top triangle a prism to z=0, all
        # unioned, then cut to the patch. Every stone edge stays a straight line.
        hmin = np.nanmin(H)
        prisms = []
        for d in parts:
            p = np.array(d["p"]); M = np.array(d["m"]).reshape(4, 3)
            w = (p @ M[:3] + M[3]) * mpu
            for q in d["q"]:
                A, B, C, E = w[q[:4]]
                for t in ((A, B, C), (A, C, E)):
                    t = np.array(t)
                    xy = np.c_[t[:, 0] - (cx - W / 2), t[:, 2] - (cy - D / 2)]
                    z = t[:, 1] * a.relief - hmin + a.under
                    cr = lambda u, v: u[0] * v[1] - u[1] * v[0]
                    if cr(xy[1] - xy[0], xy[2] - xy[0]) < 0: xy = xy[::-1]; z = z[::-1]
                    if abs(cr(xy[1] - xy[0], xy[2] - xy[0])) < 1e-6: continue
                    V = np.r_[np.c_[xy, np.zeros(3)], np.c_[xy, z]].astype(np.float32)
                    F = np.array([[0, 2, 1], [3, 4, 5], [0, 1, 4], [0, 4, 3], [1, 2, 5], [1, 5, 4], [2, 0, 3], [2, 3, 5]], np.uint32)
                    pm = m3.Manifold(m3.Mesh(vert_properties=V, tri_verts=F))
                    if pm.num_vert(): prisms.append(pm)
        S = m3.Manifold.batch_boolean(prisms, m3.OpType.Add) ^ m3.Manifold.cube([W, D, 100])
        print(f"vector floor from {len(prisms)} triangles")
        if a.terrace:
            # flat-topped stones: cut every stone at one level (crisp flat tops, edges still the
            # floor's own lines) and fill the grooves to an even floor (no pits where stones meet)
            R = float(np.nanmax(H) - np.nanmin(H))
            a.top_level = a.under + a.terrace[0] * R
            groove = a.under + a.terrace[1] * R
            S = (S ^ m3.Manifold.cube([W, D, a.top_level])) + m3.Manifold.cube([W, D, groove])
            print(f"terraced: stone tops at {a.top_level:.1f} mm, grooves {a.top_level - groove:.1f} mm deep")
    else:
        S = slab(xs, ys, top)

    across = a.base_across * a.scale + 2 * a.clear
    r = across / 2 / np.cos(np.pi / 8)
    span = 2 * r
    pockets = []
    for k in (-1, 1):
        px, py = W / 2 + k * (across / 2 + a.gap / 2), D / 2
        X, Y = np.meshgrid(xs - xs[0], ys - ys[0])
        inside = np.hypot(X - px, Y - py) <= r
        floor = float(top[inside].min()) - a.pocket_wall
        if a.flush and getattr(a, "top_level", None):
            floor = a.top_level - 4.0 * a.scale
        elif a.flush:
            # the base's top level with the stone round the pocket: the floor exactly one
            # base height (4 mm at scale 1) under the rim's middle height
            rim = (np.hypot(X - px, Y - py) > r) & (np.hypot(X - px, Y - py) <= r + 4)
            floor = float(np.median(top[rim])) - 4.0 * a.scale
        depth = float(top[inside].max()) - floor + 1
        pockets.append((px, py, floor, float(top[inside].max()) - floor))
        cut = m3.Manifold.cylinder(depth + 1, r, r, 8).rotate([0, 0, 22.5]).translate([px, py, floor])
        S = S - cut
    for px, py, fl, dep in pockets:
        print(f"pocket at ({px:.1f}, {py:.1f}) mm: {across:.1f} mm across flats, floor {fl:.1f} mm up, {pocket_wall_text(a, dep)}")
    m = S.to_mesh()
    V = np.asarray(m.vert_properties)[:, :3]; F = np.asarray(m.tri_verts)
    with open(a.out, "wb") as f:
        T = V[F]
        n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
        rec = np.zeros(len(F), np.dtype([("n", "<3f4"), ("v", "<9f4"), ("a", "<u2")]))
        rec["n"] = n; rec["v"] = T.reshape(-1, 9)
        f.write(b"stage_base".ljust(80, b" ")); f.write(np.uint32(len(F)).tobytes()); f.write(rec.tobytes())
    print(f"-> {a.out}: {W:.0f} x {D:.0f} x {V[:, 2].max():.1f} mm, {len(F)} triangles, {S.num_prop() if False else ''}watertight genus {S.genus()}")


def pocket_wall_text(a, dep):
    return f"walls {a.pocket_wall:.1f}-{dep:.1f} mm deep (the base is {4 * a.scale:.1f} mm tall)"


if __name__ == "__main__":
    main()
