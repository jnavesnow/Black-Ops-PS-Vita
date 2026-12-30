#!/usr/bin/env python3
"""tools/zonecuts.py: what the Vita leaves out of every zone of the install (PC shaders, sound data), as a table the engine
reserves memory with (engine/src/database/vita_zone_cuts.h)."""
import subprocess,os,glob,re,sys
from concurrent.futures import ThreadPoolExecutor
T=os.path.dirname(os.path.dirname(os.path.abspath(__file__))); G=os.path.expanduser('~/Documents/Call of Duty - Black Ops/zone')
def one(f):
    p=subprocess.run([T+'/build/account',f,'/dev/null'],capture_output=True,text=True); m=re.search(r'^CUTS (.*)$',p.stdout,re.M)
    return os.path.basename(f)[:-3],[int(x) for x in m[1].split()] if m and 'MISMATCH' not in p.stdout else None
F=sorted(glob.glob(G+'/*/*.ff'))
with ThreadPoolExecutor(5) as e: R=list(e.map(one,F))
bad=[n for n,c in R if not c]; R=[(n,c) for n,c in R if c]; print(len(R),'zones; not read:',*bad)
print('most cuts in one zone',max(c[10] for n,c in R),max(c[11] for n,c in R),max(c[12] for n,c in R))
with open(T+'/engine/src/database/vita_zone_cuts.h','w') as o:
    o.write('// Made by tools/zonecuts.py. Zone, its sizes of blocks 4 5 6 in the file, and the bytes of each that the Vita reads past.\n')
    for n,c in R:
        if c[7]+c[8]+c[9]: o.write(f'{{ "{n}", {{ {c[4]}, {c[5]}, {c[6]} }}, {{ {c[7]}, {c[8]}, {c[9]} }} }},\n')
