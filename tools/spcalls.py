import re,os,sys,glob,collections
root='engine/src'; names=set()
for p in glob.glob(root+'/**/*.cpp',recursive=True)+glob.glob(root+'/**/*.h',recursive=True)+glob.glob(root+'/**/*.inl',recursive=True):
    t=open(p,encoding='latin-1').read()
    for m in re.finditer(r'\{\s*"([a-zA-Z_][a-zA-Z0-9_]*)"\s*,\s*&?[A-Za-z_:(]',t): names.add(m.group(1).lower())
np=set(re.findall(r'"([a-z0-9_]+): not ported',open(root+'/game_sp/g_scr_sp_notported.cpp',encoding='latin-1').read()))
kw=set('if while for switch return wait waittill waittillmatch notify endon thread else foreach case default break continue isdefined'.split())
dirs=sys.argv[1:]
for ext in ('.gsc','.csc'):
    defs=set(); calls=collections.defaultdict(lambda: collections.Counter())
    for d in dirs:
        for p in glob.glob(d+'/*'):
            if not (p.endswith(ext)): continue
            t=open(p,encoding='latin-1').read(); t=re.sub(r'/#.*?#/','',t,flags=re.S); t=re.sub(r'/\*.*?\*/','',t,flags=re.S); t=re.sub(r'//[^\n]*','',t); t=re.sub(r'"(\\.|[^"\\\n])*"','""',t)
            for m in re.finditer(r'^([A-Za-z_]\w*)\s*\([^;{}]*\)\s*\{',t,flags=re.M): defs.add(m.group(1).lower())
            for m in re.finditer(r'(?<![\w\\:#])([A-Za-z_]\w*)\s*\(',t): calls[m.group(1).lower()][os.path.basename(p)]+=1
    miss=[(c,sum(v.values()),v) for c,v in calls.items() if c not in defs and c not in kw and (c not in names or c in np)]
    print('==',ext,len(calls),'different calls;',len(miss),'missing in the engine')
    for c,n,v in sorted(miss,key=lambda x:-x[1]): print('  %-34s %3d %s %s'%(c,n,'(marked)' if c in np else '(unknown)',', '.join(k for k,_ in v.most_common(4))))
