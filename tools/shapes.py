#!/usr/bin/env python3
"""tools/shapes.py pak [from|part of name]: the models of a pak: number, name, radius, and of their finest detail each part's triangles, material, programs, blend, sort."""
import struct,re,sys
h=open('vita/gfxpack.h').read(); en=[x.strip() for x in re.search(r'enum GpSection \{(.*?)\}',h)[1].split(',')]; d=open(sys.argv[1],'rb').read(); S={n:struct.unpack_from('<III',d,192+12*i) for i,n in enumerate(en[:33])}
nm=S['GP_NAMES'][0]; name=lambda o: d[nm+o:d.index(b'\0',nm+o)].decode(errors='replace'); at,by,c=S['GP_SHAPE']; z=by//c; P=S['GP_PART']; M=S['GP_MAT']; G=S['GP_PROG']; T=S['GP_TEX']; w=sys.argv[2] if len(sys.argv)>2 else '0'
B='opaque cutout blend add mul mul2 premul screen'.split()
for i in range(c):
    o=at+z*i; n=name(struct.unpack_from('<I',d,o+52)[0])
    if (w.isdigit() and i<int(w)) or (not w.isdigit() and w not in n): continue
    part=struct.unpack_from('<4H',d,o+36); parts=struct.unpack_from('<4H',d,o+44); print(i,n,'radius %.1f'%struct.unpack_from('<f',d,o+16)[0],'bones',struct.unpack_from('<H',d,o+64)[0],'parts',parts)
    for k in range(parts[0]):
        ix,base,cnt,mat=struct.unpack_from('<IIHH',d,P[0]+12*(part[0]+k)); m=M[0]+M[1]//M[2]*mat; t=struct.unpack_from('<4H',d,m); pr,bl,cu,zw,of,la,lm,li,so,gl,ed,pa=d[m+8:m+20]; g=G[0]+32*pr; tx=T[0]+20*t[0]; print('   ',cnt//3,'tris',name(struct.unpack_from('<I',d,m+24)[0]),d[g:g+12].strip(b'\0').decode(),d[g+12:g+32].strip(b'\0').decode(),B[bl],'sort',so,'zwrite',zw,'offset',of,'| picture',name(struct.unpack_from('<I',d,tx+16)[0]),struct.unpack_from('<HH',d,tx+8),'kind',d[tx+13])
