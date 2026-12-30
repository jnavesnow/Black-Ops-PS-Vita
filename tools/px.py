# mean colour of small squares of a picture: px.py picture x,y[,size] ...   (positions in the picture's own size, 0..1)
import sys, subprocess, struct, os, tempfile
p = sys.argv[1]; t = tempfile.mktemp(suffix='.bmp'); subprocess.run(['sips', '-s', 'format', 'bmp', p, '--out', t], stdout=subprocess.DEVNULL, check=True); d = open(t, 'rb').read(); os.remove(t)
at, = struct.unpack_from('<I', d, 10); w, h, _, bits = struct.unpack_from('<iiHH', d, 18); n = bits // 8; row = (w * n + 3) & ~3
def px(x, y): q = at + (y if h < 0 else abs(h) - 1 - y) * row + x * n; return d[q + 2], d[q + 1], d[q]
H = abs(h); out = []
for a in sys.argv[2:]:
    v = [float(q) for q in a.split(',')]; s = int((v[2] if len(v) > 2 else .01) * w); X, Y = int(v[0] * w), int(v[1] * H); m = [px(x, y) for y in range(max(0, Y - s), min(H, Y + s + 1)) for x in range(max(0, X - s), min(w, X + s + 1))]; out.append('%s: %3d %3d %3d' % (a, *[sum(q[k] for q in m) / len(m) for k in range(3)]))
print(p, '%dx%d' % (w, H), *out, sep='\n  ')
