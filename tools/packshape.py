#!/usr/bin/env python3
"""tools/packshape.py MAP PART-OF-A-MATERIAL'S-NAME: the shapes of build/MAP.pak that use it, all their parts, and where they stand."""
import struct,sys
d=open(f'build/{sys.argv[1]}.pak','rb').read(); w=sys.argv[2]
names="TEX TEXDATA PROG MAT WVERT WINDEX CLUSTER MASK BRUSH SHAPE PART SVERT SINDEX INST CELL PORTAL PVERT NODE PLANE LIGHT EXPO EXPOPLANE LOOK SKY NAMES SKIN BASE WEIGHT GRIDROW GRIDRAW GRIDPOINT GRIDCUBE LAMP BUNCH".split()
o=16+32+24+48+48+8+12+4; S={n:struct.unpack_from('<3I',d,o+12*i) for i,n in enumerate(names)}
def nm(a): p=S['NAMES'][0]+a; return d[p:d.index(b'\0',p)].decode('latin-1')
M=[struct.unpack_from('<4H12BfI',d,S['MAT'][0]+28*i) for i in range(S['MAT'][2])]; P=[struct.unpack_from('<IIHH',d,S['PART'][0]+12*i) for i in range(S['PART'][2])]
G=[(d[S['PROG'][0]+32*i:][:12].rstrip(b'\0').decode(),d[S['PROG'][0]+32*i+12:][:20].rstrip(b'\0').decode()) for i in range(S['PROG'][2])]
T=[struct.unpack_from('<IIHHBBBBI',d,S['TEX'][0]+20*i) for i in range(S['TEX'][2])]
def mat(i): m=M[i]; return f"{nm(m[17])} prog {G[m[4]]} blend {m[5]} cull {m[6]} z {m[7]} sort {m[12]} tex " + ' '.join(f"{nm(T[t][8])}({T[t][2]}x{T[t][3]} f{T[t][5]})" for t in m[:1+m[9]])
sz=S['SHAPE'][1]//S['SHAPE'][2]
for i in range(S['SHAPE'][2]):
    b=S['SHAPE'][0]+sz*i; f=struct.unpack_from('<9f4H4HIIIHH',d,b); at,n=f[9:13],f[13:17]
    if not any(w in nm(M[P[p][3]][17]) for l in range(4) for p in range(at[l],at[l]+n[l])): continue
    print('shape',i,nm(f[17]),'dist',f[5:9])
    for l in range(4):
        for p in range(at[l],at[l]+n[l]): print('  lod',l,'part',p,P[p][2],mat(P[p][3]))
    iz=S['INST'][1]//S['INST'][2]
    for k in range(S['INST'][2]):
        q=S['INST'][0]+iz*k; m=struct.unpack_from('<12f',d,q); c=d[q+48:q+72]; lo=struct.unpack_from('<7f',d,q+72); s=struct.unpack_from('<HHB',d,q+100)
        if s[0]==i: print('   stands at %.0f %.0f %.0f'%(m[3],m[7],m[11]),'cull',lo[6],'light',c.hex(),'mask',s[1])
for i,m in enumerate(M):
    if w in nm(m[17]): print('material',i,mat(i))
