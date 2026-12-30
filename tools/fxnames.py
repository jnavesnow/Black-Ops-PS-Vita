#!/usr/bin/env python3
"""tools/fxnames.py [from] [count]: the materials of an .fx file with their flags, for the picture of vita_fxsheet."""
import struct,re,sys
h=open('vita/gfxpack.h').read(); en=[x.strip() for x in re.search(r'enum GpSection \{(.*?)\}',h)[1].split(',')]; d=open('build/zombie_theater.fx','rb').read(); S={n:struct.unpack_from('<III',d,192+12*i) for i,n in enumerate(en[:33])}
nm=S['GP_NAMES'][0]; name=lambda o: d[nm+o:d.index(b'\0',nm+o)].decode(errors='replace'); at,by,c=S['GP_MAT']; z=by//c; T=S['GP_TEX'][0]; B='opaque cutout blend add mul mul2 premul screen'.split()
F=re.search(r'enum \{([^}]*GF_ADD[^}]*)\}',h)[1]; fl=[(m[1],int(eval(m[2]))) for m in re.finditer(r'(GF_\w+) = ([0-9x<< ]+)',F)]
a=int(sys.argv[1]) if len(sys.argv)>1 else 0; n=int(sys.argv[2]) if len(sys.argv)>2 else c
for i in range(a,min(c,a+n)):
    o=at+z*i; na,tx=struct.unpack_from('<IH',d,o); g,bl,cu,de,so,of=d[o+6:o+12]; w,h_=struct.unpack_from('<HH',d,T+20*tx+8); print(i,'row',(i-a)//15,'col',(i-a)%15,name(na),B[bl] if bl<8 else bl,'sort',so,' '.join(k[3:] for k,v in fl if g&v),w,h_)
