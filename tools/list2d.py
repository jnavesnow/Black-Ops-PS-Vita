#!/usr/bin/env python3
"""The display's pictures of a pack, largest first, with the materials that use them.  tools/list2d.py build/cuba.2d [how many]"""
import struct,sys
d=open(sys.argv[1],'rb').read(); H=16+32+24+48+48+8+12+4
sec=[struct.unpack_from('<3I',d,H+12*i) for i in range(34)]
def name(o): a=sec[24][0]+o; return d[a:d.index(b'\0',a)].decode('latin-1')
mats={}
for i in range(sec[3][2]):
    m=struct.unpack_from('<4H12BfI',d,sec[3][0]+28*i)
    for t in set(m[:2]): mats.setdefault(t,[]).append(name(m[17]))
T=[]
for i in range(sec[0][2]):
    at,by,w,h,lv,fm,cl,ki,nm=struct.unpack_from('<IIHH4BI',d,sec[0][0]+20*i); T.append((by,w,h,name(nm),mats.get(i,[])))
T.sort(key=lambda x:-x[0])
for t in T[:int(sys.argv[2]) if len(sys.argv)>2 else 60]: print(f'{t[0]/1024:7.0f} KB {t[1]}x{t[2]} {t[3]}: {", ".join(t[4][:3])}')
print(f'{sum(t[0] for t in T)/1048576:.1f} MB in {len(T)}')
