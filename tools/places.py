#!/usr/bin/env python3
"""tools/places.py <log>: names for the "VITA place" lines of the counting build: who calls the system or walks memory, per engine step."""
import sys,re,subprocess,os,bisect
T=os.path.dirname(os.path.dirname(os.path.abspath(__file__))); L=open(sys.argv[1],errors='replace').read()
S=sorted((int(l.split()[0],16)&~1,l.split(None,2)[2]) for l in subprocess.run([os.path.expanduser('~/vitasdk/bin/arm-vita-eabi-nm'),'-C','--defined-only',T+'/build/count/blackops.elf'],capture_output=True,text=True).stdout.splitlines() if len(l.split())>=3 and l.split()[1] in 'tTwW')
A=[s[0] for s in S]; d=int(re.search(r'VITA places: anchor ([0-9a-f]+)',L)[1],16)-next(a for a,n in S if n.startswith('vita_anchor'))
P={}
for w,a,c,b in re.findall(r'VITA place (\S+) ([0-9a-f]+) calls ([\d.]+) bytes (\d+)',L):
    a=int(a,16)-d; k=(w,S[bisect.bisect(A,a)-1][1][:80]); p=P.setdefault(k,[0,0]); p[0]+=float(c); p[1]+=int(b)
tot={}
for (w,n),(c,b) in P.items(): t=tot.setdefault(w,[0,0]); t[0]+=c; t[1]+=b
for w,(c,b) in sorted(tot.items(),key=lambda x:-x[1][0]): print(f'total {w:10} calls {c:8.0f} bytes {b:9}')
for (w,n),(c,b) in sorted(P.items(),key=lambda x:-(x[1][0]*(300 if x[0][0] in('clock','mutex','sleep','signal','wait') else 30)+x[1][1]))[:60]: print(f'{w:10} calls {c:8.1f} bytes {b:9}  {n}')
