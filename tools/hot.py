#!/usr/bin/env python3
"""tools/hot.py [profile] [n]: the functions whose code ran most in the counting build's run (tools/build.py --count): block runs per engine step, calls per step, the busiest block."""
import re,subprocess,sys
p=sys.argv[1] if len(sys.argv)>1 else 'build/play.profdata'; n=int(sys.argv[2]) if len(sys.argv)>2 else 45; STEPS=int(sys.argv[3]) if len(sys.argv)>3 else 800
t=subprocess.run(['xcrun','llvm-profdata','show','--all-functions','--counts',p],capture_output=True,text=True).stdout
names=subprocess.run
r=[]
for m in re.finditer(r'\n  (\S.*):\n    Hash: \S+\n    Counters: \d+\n(?:    Function count: (\d+)\n)?(?:    Block counts: \[(.*?)\])?',t):
    b=[int(x) for x in re.findall(r'\d+',m[3] or '')]; r.append((sum(b)+(int(m[2]) if m[2] else 0),int(m[2] or 0),max(b or [0]),m[1]))
r.sort(reverse=True); tot=sum(x[0] for x in r); d=subprocess.run(['c++filt'],input='\n'.join(re.sub(r'^.*[;:]','',x[3]) for x in r[:n]),capture_output=True,text=True).stdout.split('\n')
print('per step: blocks', tot//STEPS)
for (a,c,mx,name),q in zip(r,d): print(f'{a/STEPS:9.0f} {100*a/tot:5.1f}%  calls {c/STEPS:8.1f}  most {mx/STEPS:9.0f}  {q[:90]}')
