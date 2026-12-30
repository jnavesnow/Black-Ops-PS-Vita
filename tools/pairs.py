#!/usr/bin/env python3
# tools/pairs.py: every pair of programs named in the baked packs: does the vertex program hand over all that the fragment program reads (also with the light of one or two effects, x and y)?
import struct,glob,os,re,subprocess,sys
os.chdir(os.path.dirname(os.path.abspath(__file__))+'/..'); L={}
for l in open('shaders/list.txt'):
    w=l.split()
    if len(w)>3: L[w[0]]=(w[1],w[2],w[3:])
memo={}
def face(n):
    if n in memo: return memo[n]
    if n not in L: memo[n]=None; return None
    k,f,d=L[n]; t=subprocess.run(['clang','-E','-P','-x','c']+['-D'+x if '=' in x else '-D'+x+'=1' for x in d]+['shaders/'+f],capture_output=True,text=True).stdout
    i=t.rindex(' main('); a=t[i:t.index('{',i)]; memo[n]={m[1]:m[0] for m in re.findall(r'(\w+) \w+ : (TEXCOORD\d|COLOR\d)',a)}; return memo[n]
P={}
for f in glob.glob('build/*.pak')+glob.glob('build/*guns/*.gun'):
    with open(f,'rb') as h:
        b=h.read(4096); at=16+32+24+48+48+8+12+4; o=struct.unpack_from('<III',b,at+2*12)
        if b[:4]!=b'BOPG' and struct.unpack_from('<I',b)[0]!=0x47504f42: continue
        h.seek(o[0]); q=h.read(o[1])
    for i in range(o[2]): r=q[i*32:i*32+32]; P.setdefault((r[:12].split(b'\0')[0].decode(),r[12:].split(b'\0')[0].decode()),set()).add(os.path.basename(f))
bad=0
for (v,f),w in sorted(P.items()):
    if (v,f)==('ku','mh'): v='kuh' # gfx.cpp does this
    base,*_=v.split('+')
    for x in ('','x','y'):
        model=v[0] in 'mk'; a,b=face(base+x+'_v'),face(f+('' if model or not x else x)+'_f')
        if a is None or b is None:
            if not x: print('no program',v,f,sorted(w)[:3]); bad+=1
            continue
        miss=[k for k in b if k not in a or int(a[k][-1])<int(b[k][-1])]
        if miss: bad+=1; print('!!',v+x,f,miss,sorted(w)[:4],len(w))
print(len(P),'pairs,',bad,'do not fit')
