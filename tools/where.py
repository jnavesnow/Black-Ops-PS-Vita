#!/usr/bin/env python3
"""Names for the addresses in a "VITA stack:" line of a log.   tools/where.py [log]
tools/where.py LOG-OF-THE-EMULATOR (build/emu-mp.log): where it crashed. The program is loaded a page higher than its file says."""
import sys,re,subprocess,os,bisect
T=os.path.dirname(os.path.dirname(os.path.abspath(__file__))); log=sys.argv[1] if len(sys.argv)>1 else T+'/build/emu/ux0/data/blackops/log.txt'
S=sorted((int(l.split()[0],16)&~1,l.split()[2]) for l in subprocess.run([os.path.expanduser('~/vitasdk/bin/arm-vita-eabi-nm'),'-C','--defined-only',T+'/'+os.environ.get('ELF','build/blackops.elf')],capture_output=True,text=True).stdout.splitlines() if len(l.split())>=3 and l.split()[1] in 'tTwW')
A=[s[0] for s in S]; anchor=next(a for a,n in S if n.startswith('vita_anchor'))
for l in open(log,errors='replace'):
    m=re.match(r'VITA stack: anchor ([0-9a-f]+)(.*)',l)
    if not m: continue
    d=int(m[1],16)-anchor
    for w in m[2].split():
        a=int(w,16)-d; i=bisect.bisect(A,a)-1; print(f'  {a:08x} {S[i][1]}+{a-S[i][0]:x}')
load=0
for l in open(log,errors='replace'):
    m=re.search(r'Loaded module segment 0 @ \[0x([0-9a-fA-F]+) - 0x[0-9a-fA-F]+ / 0x([0-9a-fA-F]+)\].*eboot',l)
    if m: load=int(m[1],16)-int(m[2],16)
    m=re.search(r'\[fault\]: (.*?) by thread.*pc 0x([0-9a-f]+)',l)
    if m: a=int(m[2],16)-load; i=bisect.bisect(A,a)-1; print(f'  {m[1]}: {a:08x} {S[i][1]}+{a-S[i][0]:x}')
    m=re.match(r'PC: 0x([0-9a-f]+).*LR: 0x([0-9a-f]+)',l) # the program was ended by an exception: where it was and who had called last
    if m:
        for w,x in (('at',m[1]),('called from',m[2])): a=int(x,16)-load; i=bisect.bisect(A,a)-1; print(f'  {w}: {a:08x} {S[i][1]}+{a-S[i][0]:x}')
