# tools/programs.py: the programs a freshly baked map asks for (build/bake-programs.txt) that shaders/list.txt lacks are added there; then sh shaders/make.sh 110 and tools/build.py.
import re
L=open('shaders/list.txt').read(); have={l.split()[0] for l in L.splitlines() if l.strip()}; new=[]
for q in open('build/bake-programs.txt').read().split():
    v,f=q.split('|')
    if v+'_v' not in have: print('no points program',v)
    if f+'_f' in have or f+'_f' in [x.split()[0] for x in new]: continue
    m=re.fullmatch(r'w([brt])([bmta]{0,3})(d?)',f)
    if not m: print('do not know',q,'(add it by hand)'); continue
    new.append(f"{f}_f f world.cg W{' CUT' if m[1]=='t' else ''}"+''.join(f' L{i}={c.upper()}' for i,c in enumerate(m[2]))+(' DYN' if m[3] else ''))
i=L.index('flat_v v'); open('shaders/list.txt','w').write(L[:i]+''.join(x+'\n' for x in new)+L[i:]); print('\n'.join(new) or 'nothing missing')
