#!/usr/bin/env python3
# tools/roomlist.py room-0.txt room-1.txt > bake/lists/<map>-room.txt: of two lists the game wrote some seconds apart ("+set vita_room 8 28"), the first without the things that had left or moved by the second.
import re, sys
def read(p):
    L = open(p).read().split('\n'); out = []; i = 1
    while i < len(L):
        m = re.match(r'model (\S+) .* bones (\d+) ', L[i]); n = int(m[2]) if m else 0
        if m: out.append((m[1], L[i], L[i + 1:i + 1 + n]))
        i += n + 1
    return L[0], out
head, a = read(sys.argv[1]); b = read(sys.argv[2])[1]; print(head)
for name, line, bones in a:
    f = [float(x) for x in ' '.join(bones).split()]
    if any(n == name and len(q) == len(bones) and all(abs(x - y) < 0.01 for x, y in zip(f, map(float, ' '.join(q).split()))) for n, _, q in b): print(line); print('\n'.join(bones))
