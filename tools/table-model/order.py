"The order to draw triangles in, so that a graphics card which remembers its last points works each one out as seldom as possible."
import numpy as np

def order(tri, n, k=16):
    "tri: triangles of point numbers below n. Fans round one point after another (Sander, Nehab, Barczak 2007), k = points remembered"
    tri = np.asarray(tri).tolist(); at = [[] for _ in range(n)]
    for i, t in enumerate(tri):
        for v in t: at[v].append(i)
    left = [len(a) for a in at]; when = [0] * n; done = [False] * len(tri); out = []; dead = []; time = k + 1; scan = 0; f = 0
    while f >= 0:
        near = []
        for i in at[f]:
            if done[i]: continue
            done[i] = True; out.append(tri[i])
            for v in tri[i]:
                dead.append(v); near.append(v); left[v] -= 1
                if time - when[v] > k: when[v] = time; time += 1
        f, best = -1, -1
        for v in near:
            if left[v] > 0:
                p = time - when[v] if time - when[v] + 2 * left[v] <= k else 0
                if p > best: f, best = v, p
        while f < 0 and dead:
            v = dead.pop()
            if left[v] > 0: f = v
        while f < 0 and scan < n:
            if left[scan] > 0: f = scan
            else: scan += 1
        if f < 0: break
    assert len(out) == len(tri)
    return np.array(out)
