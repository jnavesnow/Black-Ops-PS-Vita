#!/usr/bin/env python3
"""tools/sp.py NAME|0xADDRESS ...: the campaign program's (BlackOpsZm.exe, the owner's own) code of a script function or of an address, with strings and the names the engine's sources give to addresses ("SP 0x..."). tools/sp.py -t NAME: only where it is."""
import sys,os,re,struct,bisect,glob,pickle
os.chdir(os.path.dirname(os.path.abspath(__file__))+'/..'); X='build/x/exe/'; EXE=os.path.expanduser('~/Documents/Call of Duty - Black Ops/BlackOpsZm.exe')
d=open(EXE,'rb').read(); BASE=0x400000; e=struct.unpack_from('<I',d,0x3c)[0]; n=struct.unpack_from('<H',d,e+6)[0]; o=struct.unpack_from('<H',d,e+20)[0]
SEC=[struct.unpack_from('<IIII',d,e+24+o+40*i+8) for i in range(n)]
def at(v):
    for vs,va,rs,ro in SEC:
        if BASE+va<=v<BASE+va+rs: return ro+v-BASE-va
def u32(v):
    a=at(v); return struct.unpack_from('<I',d,a)[0] if a is not None and a+4<=len(d) else None
def va(off):
    for vs,a,rs,ro in SEC:
        if ro<=off<ro+rs: return BASE+a+off-ro
def text(v):
    a=at(v)
    if a is None or v<0x996000: return None
    z=d.find(b'\0',a,a+200); s=d[a:z]
    return s.decode() if z>0 and len(s)>1 and all(32<=c<127 or c in(10,9) for c in s) else None
def fl(v):
    a=at(v); return struct.unpack_from('<f',d,a)[0] if a is not None and 0x996000<=v<0xb5b000 else None
def table(name): # {name, function, type}
    out=[]
    for m in re.finditer(re.escape(name.encode()+b'\0'),d,re.I):
        v=va(m.start())
        if v is None or v%4: continue
        for r in re.finditer(re.escape(struct.pack('<I',v)),d[at(0x996000):]):
            q=va(at(0x996000)+r.start())
            if q and q%4==0:
                f=u32(q+4)
                if f and 0x401000<=f<0x996000: out.append((q,f))
    return out
def names(): # tools/sp-names.txt: "address name", found by hand (this build is older than the one the engine's comments quote)
    N={}
    if os.path.exists('tools/sp-names.txt'):
        for l in open('tools/sp-names.txt'):
            p=l.split(None,1)
            if len(p)==2 and p[0][0]!='#': N[int(p[0],16)]=p[1].strip()
    return N
def lines():
    c=X+'index.pickle'
    if os.path.exists(c): return pickle.load(open(c,'rb'))
    A=[];P=[];pos=0
    for l in open(X+'all.s','rb'):
        m=re.match(rb'\s*([0-9a-f]+):',l)
        if m: A.append(int(m.group(1),16)); P.append(pos)
        pos+=len(l)
    pickle.dump((A,P),open(c,'wb')); return A,P
def show(a,most=900):
    A,P=lines(); N=names(); f=open(X+'all.s','rb'); i=bisect.bisect_left(A,a); f.seek(P[i]); far=a; k=0; print('---- 0x%08x %s'%(a,N.get(a,'')))
    while k<most:
        l=f.readline().decode('latin-1').rstrip(); m=re.match(r'\s*([0-9a-f]+):\s*(.*)',l)
        if not m: continue
        v=int(m.group(1),16); t=re.sub(r'\s+',' ',m.group(2)); note=''
        for h in re.findall(r'0x([0-9a-f]{6,8})',t):
            x=int(h,16)
            if x in N: note+=' ; '+N[x]
            elif text(x): note+=' ; "'+text(x).replace('\n','\\n')+'"'
            elif 'xmm' in t or 'fl' in t or 'fm' in t or 'fa' in t or 'fc' in t or 'fd' in t:
                g=fl(x)
                if g is not None: note+=' ; %g'%g
        for h in re.findall(r'(?:ptr|jmp|j\w+) (?:\[)?0x([0-9a-f]{6,8})',t):
            x=int(h,16)
            if t[0]=='j' and a<=x<a+0x3000: far=max(far,x)
        print('%x: %s%s'%(v,t,note)); k+=1
        if (t.startswith('ret') or (t.startswith('jmp') and 'ptr' not in t)) and v>=far: break
        if t.startswith('int3') : break
for w in sys.argv[1:]:
    if w=='-t': continue
    if w.startswith('0x'): show(int(w,16)); continue
    T=table(w); print(w,' '.join('table 0x%x -> 0x%x'%t for t in T) or 'not found')
    if '-t' not in sys.argv:
        for f in sorted(set(t[1] for t in T)): show(f)
