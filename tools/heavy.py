#!/usr/bin/env python3
"""tools/heavy.py pak x y z yaw [pitch]: what a view is made of, from the pak alone (rooms reached through doorways, boxes in the view): the models with the most triangles and draws, how far and how large on the screen they are."""
import struct,re,sys,math,collections
d=open(sys.argv[1],'rb').read(); h=open('vita/gfxpack.h').read(); en=[x.strip() for x in re.search(r'enum GpSection \{(.*?)\}',h)[1].split(',') if x.strip()]; S={n:struct.unpack_from('<III',d,192+12*i) for i,n in enumerate(en) if n!='GP_SECTIONS'}
E=[float(v) for v in sys.argv[2:5]]; yaw=math.radians(float(sys.argv[5])); pit=math.radians(float(sys.argv[6]) if len(sys.argv)>6 else 0); tx=math.tan(math.radians(65/2))*(960/544)/(4/3); ty=tx*544/960
F=(math.cos(yaw)*math.cos(pit),math.sin(yaw)*math.cos(pit),-math.sin(pit)); L=(-math.sin(yaw),math.cos(yaw),0); U=(F[1]*L[2]-F[2]*L[1],F[2]*L[0]-F[0]*L[2],F[0]*L[1]-F[1]*L[0])
dot=lambda a,b:a[0]*b[0]+a[1]*b[1]+a[2]*b[2]
PL=[tuple(F[k]*tx-s*L[k] for k in range(3)) for s in(1,-1)]+[tuple(F[k]*ty-s*U[k] for k in range(3)) for s in(1,-1)]+[F]
def box(lo,hi): return all(sum((hi[k] if p[k]>0 else lo[k])*p[k] for k in range(3))-dot(p,E)>=0 for p in PL)
nc=S['GP_CELL'][2]; cells=[struct.unpack_from('<6fHH',d,S['GP_CELL'][0]+28*i) for i in range(nc)]
def port(i): o=S['GP_PORTAL'][0]+24*i; pl=struct.unpack_from('<4f',d,o); v,n,to,_=struct.unpack_from('<4H',d,o+16); return pl,[struct.unpack_from('<3f',d,S['GP_PVERT'][0]+12*(v+k)) for k in range(n)],to
# the room of the eye: the smallest box around it that has models
inside=[i for i,c in enumerate(cells) if all(c[k]<=E[k]<=c[k+3] for k in range(3))]; start=min(inside,key=lambda i:math.prod(cells[i][k+3]-cells[i][k] for k in range(3)))
def shown(v): # the part of the screen a doorway fills: -1..1 both ways
    p=[]; n=len(v); c=[(dot([a[k]-E[k] for k in range(3)],F),a) for a in v]
    for a in range(n):
        (z0,p0),(z1,p1)=c[a],c[(a+1)%n]
        if z0>=1: p.append(p0)
        if (z0>=1)!=(z1>=1): t=(1-z0)/(z1-z0); p.append([p0[k]+(p1[k]-p0[k])*t for k in range(3)])
    if not p: return None
    x=[]; y=[]
    for a in p: r=[a[k]-E[k] for k in range(3)]; z=dot(r,F); x.append(dot(r,L)/z/tx); y.append(dot(r,U)/z/ty)
    return [max(-1,min(x)),max(-1,min(y)),min(1,max(x)),min(1,max(y))]
rect={start:[-1,-1,1,1]}; q=[start]
while q:
    at=q.pop(0); c=cells[at]; R0=rect[at]
    for i in range(c[7]):
        pl,v,to=port(c[6]+i); side=dot(pl[:3],E)-pl[3]
        if abs(side)<8 and all(min(a[k] for a in v)-8<=E[k]<=max(a[k] for a in v)+8 for k in range(3)): r=R0[:]
        else:
            r=shown(v)
            if not r: continue
            r=[max(r[0],R0[0]),max(r[1],R0[1]),min(r[2],R0[2]),min(r[3],R0[3])]
        if r[0]>=r[2] or r[1]>=r[3]: continue
        o=rect.get(to)
        if o and r[0]>=o[0]-1e-6 and r[1]>=o[1]-1e-6 and r[2]<=o[2]+1e-6 and r[3]<=o[3]+1e-6: continue
        rect[to]=[min(o[0],r[0]),min(o[1],r[1]),max(o[2],r[2]),max(o[3],r[3])] if o else r; q.append(to)
seen=set(rect); side={}
for c,r in rect.items(): side[c]=[tuple(F[k]*r[2]*tx-L[k] for k in range(3)),tuple(L[k]-F[k]*r[0]*tx for k in range(3)),tuple(F[k]*r[3]*ty-U[k] for k in range(3)),tuple(U[k]-F[k]*r[1]*ty for k in range(3)),F]
def inroom(m,lo,hi):
    for c in rect:
        if m>>c&1 and all(sum((hi[k] if p[k]>0 else lo[k])*p[k] for k in range(3))-dot(p,E)>=0 for p in side[c]): return True
    return False
bits=0
for c in seen: bits|=1<<c
masks=[int.from_bytes(d[S['GP_MASK'][0]+16*i:S['GP_MASK'][0]+16*i+16],'little') for i in range(S['GP_MASK'][2])]
nm=S['GP_NAMES'][0]; name=lambda o:d[nm+o:d.index(b'\0',nm+o)].decode(errors='replace')
br=struct.unpack_from('<II',d,S['GP_BRUSH'][0]); wt=wd=0; pm=None
for i in range(br[0],br[0]+br[1]):
    o=S['GP_CLUSTER'][0]+40*i; b=struct.unpack_from('<6f',d,o); ix,ba,n,mat,mask,_=struct.unpack_from('<IIHHHH',d,o+24)
    if masks[mask]&bits and inroom(masks[mask],b[:3],b[3:]): wt+=n//3; wd+=pm!=(mat,ix); pm=(mat,ix+n)
sz=S['GP_SHAPE'][1]//S['GP_SHAPE'][2]; iz=S['GP_INST'][1]//S['GP_INST'][2]; T=collections.defaultdict(lambda:[0,0,0,0,1e9,0]); tt=td=0; hist=collections.Counter(); hd=collections.Counter()
skip=0
for i in range(S['GP_INST'][2]):
    if skip: skip-=1; continue
    o=S['GP_INST'][0]+iz*i; m=struct.unpack_from('<12f',d,o); b=struct.unpack_from('<6f',d,o+72); cull,sh,mask=struct.unpack_from('<fHH',d,o+96)
    if d[o+105]:
        s=S['GP_SHAPE'][0]+sz*sh; n=d[o+106]|d[o+107]<<8
        if math.dist((m[3],m[7],m[11]),E)<struct.unpack_from('<f',d,s+20)[0]:
            if not (masks[mask]&bits and inroom(masks[mask],b[:3],b[3:])): skip=n
            continue
        skip=n
    if not masks[mask]&bits: continue
    if not inroom(masks[mask],b[:3],b[3:]): continue
    far=math.dist((m[3],m[7],m[11]),E)
    if cull>0 and far>cull: continue
    s=S['GP_SHAPE'][0]+sz*sh; R=struct.unpack_from('<f',d,s+16)[0]; dist=struct.unpack_from('<4f',d,s+20); part=struct.unpack_from('<4H',d,s+36); parts=struct.unpack_from('<4H',d,s+44); l=0
    while l<4 and dist[l]>=0 and far>=dist[l]: l+=1
    if l==4 or dist[l]<0: continue
    t=sum(struct.unpack_from('<H',d,S['GP_PART'][0]+12*(part[l]+k)+8)[0]//3 for k in range(parts[l])); sc=math.sqrt(m[0]**2+m[4]**2+m[8]**2); px=R*sc/max(far,1)/tx*960; x=T[sh]; x[0]+=1; x[1]+=t; x[2]+=parts[l]; x[3]+=far; x[4]=min(x[4],far); x[5]+=px; tt+=t; td+=parts[l]; k=int(math.log2(max(px,1))); hist[k]+=t; hd[k]+=parts[l]
print('rooms %d of %d, walls %d triangles in about %d draws, models %d in %d draws (%d things)'%(len(seen),nc,wt,wd,tt,td,sum(x[0] for x in T.values())))
print('by width on the screen: '+', '.join('%d..%d px: %d tris %d draws'%(2**k,2**(k+1),hist[k],hd[k]) for k in sorted(hist)))
nameof=lambda sh:name(struct.unpack_from('<I',d,S['GP_SHAPE'][0]+sz*sh+52)[0])
for sh,x in sorted(T.items(),key=lambda a:-a[1][1])[:28]: s=S['GP_SHAPE'][0]+sz*sh; print('%6d tris %4d draws %3d x %-44s from %4.0f, on average %4.0f away, %4.0f px  lods %s'%(x[1],x[2],x[0],nameof(sh),x[4],x[3]/x[0],x[5]/x[0],[int(v) for v in struct.unpack_from('<4f',d,s+20)]))
