#!/usr/bin/env python3
"""Every picture a map uses: size on the PC and with a limit on its longer side.  tools/textures.py zone [zone ...]"""
import zipfile,glob,os,sys,collections,struct
G=os.path.expanduser('~/Documents/Call of Duty - Black Ops/main'); T=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
where={}
for p in sorted(glob.glob(G+'/*.iwd')):
    z=zipfile.ZipFile(p)
    for i in z.infolist():
        if i.filename.lower().startswith('images/'): where[os.path.basename(i.filename.lower())[:-4]]=(z,i)
seen={}
for zone in sys.argv[1:]:
    for l in open(f'{T}/build/zones/{zone}.img'):
        f=l.rstrip('\n').split('\t'); n=f[0].lstrip(',').lower()
        if n!='?' : seen.setdefault(n,(zone,*map(int,f[1:])))
F=collections.Counter(); B=collections.Counter(); tot=collections.Counter(); cnt=collections.Counter(); miss=0; ver=collections.Counter()
SEM={0:'2d',1:'function',2:'colour',5:'normal',8:'specular',11:'water'}
for n,v in seen.items():
    w,h,d,base,loaded=v[1:6]; sem=v[7]
    if n not in where: miss+=1; continue
    z,i=where[n]; head=z.open(i).read(16); ver[head[3]]+=1; fmt=head[4]; F[fmt]+=1
    k=SEM.get(sem,str(sem)); cnt[k]+=1; w,h=max(w,1),max(h,1); full=i.file_size; tot[k,'pc']+=full
    for lim in (512,256,128):
        s=full; m=max(w,h)
        while m>lim: m//=2; s/=4
        tot[k,lim]+=s
print(len(seen),'pictures,',miss,'not in the iwd files (made by the engine or in the zone); iwi version',dict(ver),'formats',dict(F))
print(f"{'kind':10}{'count':>6}{'PC MB':>9}{'<=512':>8}{'<=256':>8}{'<=128':>8}")
for k,c in cnt.most_common(): print(f"{k:10}{c:6}"+''.join(f"{tot[k,x]/1048576:{9 if x=='pc' else 8}.1f}" for x in('pc',512,256,128)))
print(f"{'all':10}{sum(cnt.values()):6}"+''.join(f"{sum(tot[k,x] for k in cnt)/1048576:{9 if x=='pc' else 8}.1f}" for x in('pc',512,256,128)))
