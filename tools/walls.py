# tools/walls.py room.txt: which moving walls a picture held (vita_room), their draws and triangles by name.
import struct,re,sys,collections
d=open('build/zombie_pentagon.pak','rb').read(); h=open('vita/gfxpack.h').read(); en=[x.strip() for x in re.search(r'enum GpSection \{(.*?)\}',h)[1].split(',') if x.strip()]; S={n:struct.unpack_from('<III',d,192+12*i) for i,n in enumerate(en) if n!='GP_SECTIONS'}
e=open('build/five/entities.txt').read(); name={}
for b in re.findall(r'\{([^}]*)\}',e):
    x=dict(re.findall(r'"([^"]*)" "([^"]*)"',b)); m=x.get('model','')
    if m.startswith('*'): name[int(m[1:])]=x
T=collections.defaultdict(lambda:[0,0,0]); al=[0,0,0]
for l in open(sys.argv[1]):
    if not l.startswith('wall '): continue
    m=int(l.split()[1]); f,c=struct.unpack_from('<II',d,S['GP_BRUSH'][0]+32*m); t=sum(struct.unpack_from('<H',d,S['GP_CLUSTER'][0]+40*(f+k)+32)[0]//3 for k in range(c)); x=name.get(m,{}); k=re.sub(r'\d+','#',x.get('targetname','bunch' if m>=690 else '-'))
    for v in (T[k],al): v[0]+=1; v[1]+=c; v[2]+=t
print('walls %d, draws %d, triangles %d'%tuple(al))
for k,v in sorted(T.items(),key=lambda x:-x[1][1])[:16]: print('  %-34s %3d walls %4d draws %6d triangles'%(k,*v))
