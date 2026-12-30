"""Compares made data with other made data: compare.py <blackops folder> <the good folders...>. Same files? Same bytes? Where not: how many bytes differ (films are never the same twice; their size and length count)."""
import os, sys, zipfile
from concurrent.futures import ThreadPoolExecutor
new, good = sys.argv[1], sys.argv[2:]
def files(d): return {os.path.relpath(os.path.join(a, f), d): os.path.join(a, f) for a, _, c in os.walk(d) for f in c if f[0] != "."}
A, B = files(new), {}
for g in good: B.update({k: v for k, v in files(g).items() if k not in B})
def one(k):
    a, b = A[k], B[k]
    if os.path.getsize(a) != os.path.getsize(b): return k, -1, "%d instead of %d bytes" % (os.path.getsize(a), os.path.getsize(b))
    n = t = 0
    with open(a, "rb") as x, open(b, "rb") as y:
        while True:
            p, q = x.read(1 << 20), y.read(1 << 20)
            if not p: break
            t += len(p)
            if p != q:
                z = (int.from_bytes(p, "little") ^ int.from_bytes(q, "little")).to_bytes(len(p), "little"); n += len(p) - z.count(0)
    return k, n, "%.4f%% of the bytes" % (100 * n / max(1, t))
both = sorted(set(A) & set(B)); R = list(ThreadPoolExecutor(6).map(one, both)); kind = lambda k: os.path.splitext(k)[1] + (" " + k.split(os.sep)[1] if k.endswith(".gun") else "")
print("missing:", " ".join(sorted(set(B) - set(A))) or "none"); print("more than there:", " ".join(sorted(set(A) - set(B))) or "none")
for t in sorted({kind(k) for k in both}):
    r = [x for x in R if kind(x[0]) == t]; print("%-14s %4d the same, %3d differ" % (t, sum(x[1] == 0 for x in r), sum(x[1] != 0 for x in r)))
    if ".mp4" in t:
        s = [os.path.getsize(A[x[0]]) / os.path.getsize(B[x[0]]) for x in r]; print("     sizes %.2f to %.2f of the good ones" % (min(s), max(s))); continue
    for k, n, say in r:
        if n: print("    ", k, say)
