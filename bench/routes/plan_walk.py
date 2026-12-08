#!/usr/bin/env python3
"""Walk-route waypoints from a collision occupancy map (T-P2).

  build/host/engine/app/osk-sim --probe X0 Y0 X1 Y1 STEP [--probe-interior CELL] | grep '^MAP' > map.txt
  bench/routes/plan_walk.py map.txt --speed 370 X,Y X,Y ...      # visit these points in order

Prints `wp T X Y Z path 0` lines (Z = "ground", or --z for interiors) at --speed units/s. The path is an A* over
the free cells ('.' = the player capsule fits there), 8-connected without cutting blocked corners, with a cost
penalty next to occupied cells, then simplified to straight segments that keep one cell of clearance where the
corridor allows it. Always check the result on the host (OSK_ROUTE=file osk-sim) and in Vita3K: the probe samples
a grid, so props between samples can still block (the route's stuck detector reports where).
"""
import argparse
import heapq
import math
import re
import sys


def load(path):
    x0 = step = None
    ys, rows = [], []
    for line in open(path):
        line = line.rstrip("\n")
        if line.startswith("MAP "):
            line = line[4:]
        m = re.search(r"x0 (-?[\d.]+) y0 (-?[\d.]+) step ([\d.]+)", line)
        if m:
            x0, step = float(m.group(1)), float(m.group(3))
            continue
        m = re.match(r"^\s*(-?\d+) (\S+)$", line)
        if m:
            ys.append(float(m.group(1)))
            rows.append(m.group(2))
    if x0 is None or not rows:
        sys.exit(f"{path}: no osk-sim --probe map")
    return x0, step, ys, rows


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter,
                                 usage="plan_walk.py MAP [--speed U] [--z Z] X,Y X,Y ...")
    ap.add_argument("map")
    ap.add_argument("--speed", type=float, default=370.0, help="scheduled units/s (< 200 walk, > 435 sprint)")
    ap.add_argument("--z", default="ground", help="Z column (interiors: the floor height, e.g. 0)")
    # X,Y points may start with '-' (argparse would take them for options): pull them out first
    pt = re.compile(r"^-?\d+(\.\d+)?,-?\d+(\.\d+)?$")
    points = [t for t in sys.argv[1:] if pt.match(t)]
    a = ap.parse_args([t for t in sys.argv[1:] if not pt.match(t)])
    if not points:
        ap.error("give at least one X,Y point")

    x0, step, ys, rows = load(a.map)
    H, W = len(rows), min(len(r) for r in rows)
    occ = [[rows[r][c] != "." for c in range(W)] for r in range(H)]
    near = [[any(occ[j][i] for j in range(max(0, r - 1), min(H, r + 2)) for i in range(max(0, c - 1), min(W, c + 2)))
             for c in range(W)] for r in range(H)]

    def rc(x, y):
        return round((ys[0] - y) / step), round((x - x0) / step)

    def xy(r, c):
        return x0 + c * step, ys[0] - r * step

    def nearest(r, c):
        best = min(((rr - r) ** 2 + (cc - c) ** 2, rr, cc) for rr in range(H) for cc in range(W) if not near[rr][cc])
        return best[1], best[2]

    def astar(s, g):
        pq, cost, par = [(0.0, s)], {s: 0.0}, {s: None}
        while pq:
            _, u = heapq.heappop(pq)
            if u == g:
                break
            for dr in (-1, 0, 1):
                for dc in (-1, 0, 1):
                    v = (u[0] + dr, u[1] + dc)
                    if (not dr and not dc) or not (0 <= v[0] < H and 0 <= v[1] < W) or occ[v[0]][v[1]]:
                        continue
                    if dr and dc and (occ[u[0] + dr][u[1]] or occ[u[0]][u[1] + dc]):
                        continue
                    n = cost[u] + math.hypot(dr, dc) * (8 if near[v[0]][v[1]] else 1)
                    if n < cost.get(v, 1e18):
                        cost[v], par[v] = n, u
                        heapq.heappush(pq, (n + math.hypot(g[0] - v[0], g[1] - v[1]), v))
        if g not in par:
            sys.exit(f"no path {xy(*s)} -> {xy(*g)}")
        p, u = [], g
        while u:
            p.append(u)
            u = par[u]
        return p[::-1]

    def los(p, q, grid):
        n = int(math.hypot(q[0] - p[0], q[1] - p[1]) * 6) + 1
        return all(not grid[round(p[0] + (q[0] - p[0]) * k / n)][round(p[1] + (q[1] - p[1]) * k / n)] for k in range(1, n))

    def simplify(path):
        out, i = [path[0]], 0
        while i < len(path) - 1:
            j = len(path) - 1
            while j > i + 1 and not los(path[i], path[j], near):
                j -= 1
            if j == i + 1:  # tight spot: accept lines that only keep the capsule clear
                j = len(path) - 1
                while j > i + 1 and not los(path[i], path[j], occ):
                    j -= 1
            out.append(path[j])
            i = j
        return out

    pts = [nearest(*rc(*map(float, s.split(",")))) for s in points]
    out = [pts[0]]
    for s, g in zip(pts, pts[1:]):
        out += simplify(astar(s, g))[1:]
    t, prev = 0.0, None
    for p in out:
        x, y = xy(*p)
        if prev:
            t += math.hypot(x - prev[0], y - prev[1]) / a.speed
        prev = (x, y)
        print(f"wp {t:.2f} {x:.0f} {y:.0f} {a.z} path 0")


if __name__ == "__main__":
    main()
