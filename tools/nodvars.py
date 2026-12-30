#!/usr/bin/env python3
"""tools/nodvars.py: settings only the renderer makes, read by the client's code and the effects without a check, and not in vita/dvars.cpp. Nothing printed but the last line = good."""
import re,glob,os
T=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))+'/engine/src/'; reg={}; rd=lambda f: open(f,encoding='latin-1').read(); safe=set(re.findall(r'&(r_\w+)',rd(T+'../../vita/dvars.cpp')))
for f in glob.glob(T+'**/*.cpp',recursive=True):
    for m in re.finditer(r'\b(\w+)\s*=\s*(?:\([^()]*\)\s*)?_?Dvar_Register\w+\s*\(',rd(f)): reg.setdefault(m[1],set()).add(f[len(T):])
gfx={k for k,v in reg.items() if all(p.startswith('gfx_d3d') for p in v)}; n=0
for d in ('cgame','cgame_mp','EffectsCore','DynEntity','ragdoll','physics','bgame','xanim','glass','game_sp','client','client_mp','sound'):
    for f in sorted(glob.glob(T+d+'/**/*.cpp',recursive=True)):
        s=rd(f); L=s.split('\n')
        for i,l in enumerate(L,1):
            for k in set(re.findall(r'\b([a-zA-Z]\w+)->(?:current|latched|modified)',l))&gfx:
                if k not in safe and not re.search(r'!?\b'+k+r'\b(?!->)',' '.join(L[max(0,i-3):i])): print(f[len(T):],i,k); n+=1
print(n,'left')
