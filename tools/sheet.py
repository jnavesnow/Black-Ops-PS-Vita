# several pictures side by side in one: sheet.py out.png columns picture...
import sys, subprocess, struct, os, tempfile, zlib
def load(p): t = tempfile.mktemp(suffix='.bmp'); subprocess.run(['sips', '-s', 'format', 'bmp', p, '--out', t], stdout=subprocess.DEVNULL, check=True); d = open(t, 'rb').read(); os.remove(t); at, = struct.unpack_from('<I', d, 10); w, h, _, bits = struct.unpack_from('<iiHH', d, 18); n = bits // 8; row = (w * n + 3) & ~3; H = abs(h); return w, H, [d[at + (y if h < 0 else H - 1 - y) * row:][:w * n] for y in range(H)], n
out, cols = sys.argv[1], int(sys.argv[2]); P = [load(p) for p in sys.argv[3:]]; W, H = max(p[0] for p in P), max(p[1] for p in P); rows = []
for r in range(0, len(P), cols):
    for y in range(H):
        line = bytearray()
        for w, h, d, n in P[r:r + cols]:
            s = d[y] if y < h else bytes(w * n); q = bytearray(W * 3); q[0:w * 3:3] = s[2::n]; q[1:w * 3:3] = s[1::n]; q[2:w * 3:3] = s[0::n]; line += q
        rows.append(b'\0' + bytes(line).ljust(W * cols * 3, b'\0'))
c = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
open(out, 'wb').write(b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', W * cols, len(rows), 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(b''.join(rows), 6)) + c(b'IEND', b''))
