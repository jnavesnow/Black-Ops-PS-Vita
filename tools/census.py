#!/usr/bin/env python3
"""Compiles every engine file for the Vita (clang, ARMv7 + NEON, VitaSDK headers); prints what fails and why.
   tools/census.py [-c] [-j N] [filter]     -c = write objects to build/obj (default: syntax only)"""
import json,os,re,subprocess,sys,shlex,collections,concurrent.futures as cf
T=os.path.dirname(os.path.dirname(os.path.abspath(__file__))); R=T+'/engine'
V=os.path.expanduser('~/vitasdk'); S=V+'/arm-vita-eabi'
args=sys.argv[1:]; objs='-c' in args
if objs: args.remove('-c')
jobs=8
if '-j' in args: i=args.index('-j'); jobs=int(args[i+1]); del args[i:i+2]
rx=re.compile(args[0] if args else '.')
FLAGS=f"""-target armv7a-none-eabihf -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -fno-short-enums -D__vita__ -D__VITA__
 --sysroot={S} -O2 -ffunction-sections -fdata-sections""".split()
CXX=f"-nostdinc++ -isystem {S}/include/c++/15.2.0 -isystem {S}/include/c++/15.2.0/arm-vita-eabi".split()
def run(e):
    c=shlex.split(e['command'].replace('blackops-ref/ascension','blackops-vita/engine')); f=e['file'].replace('blackops-ref/ascension','blackops-vita/engine'); out=[]; skip=0
    for a in c[1:]:
        if skip: skip=0; continue
        if a in('-o','-c','-arch','-isystem'): skip=a!='-c'; continue
        if a.startswith(('-m32','-msse','-mavx','-mfpmath','-malign','-mlong-double','-stdlib','-O','-g','-D_TIME_BITS','-D_FILE_OFF')) : continue
        if a==f: continue
        out.append(a)
    cpp=not f.endswith('.c'); rel=os.path.relpath(f,R); o=os.path.join(T,'build/obj',rel+'.o'); os.makedirs(os.path.dirname(o),exist_ok=True)
    cmd=['clang++' if cpp else 'clang',*FLAGS,*(CXX if cpp else []),*out,'-isystem',S+'/include','-ferror-limit=0',f]+(['-c','-o',o] if objs else ['-fsyntax-only'])
    p=subprocess.run(cmd,capture_output=True,text=True,cwd=T)
    return rel,p.returncode,[l for l in p.stderr.splitlines() if 'error:' in l],cmd
cc=[e for e in json.load(open(T+'/build/list/compile_commands.json')) if rx.search(e['file'])]
ok=0; bad=[]; m=collections.Counter(); w=collections.defaultdict(set)
with cf.ThreadPoolExecutor(jobs) as x:
    for rel,rc,er,cmd in x.map(run,cc):
        if rc==0: ok+=1; continue
        bad.append(rel)
        for l in set(er):
            k=re.sub(r"\d+",'N',l.split('error:')[1]).strip()[:150]; m[k]+=1; w[k].add(rel)
        json.dump(cmd,open(T+'/build/lastfail.json','w'))
print(f"{ok} of {len(cc)} compile"); d=collections.Counter('/'.join(b.split('/')[:2]) for b in bad); print(dict(d.most_common(30)))
for k,n in m.most_common(25): print(n,len(w[k]),k,'|',sorted(w[k])[0])
open(T+'/build/census.txt','w').write('\n'.join(bad))
