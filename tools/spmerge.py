#!/usr/bin/env python3
"""tools/spmerge.py [-w] [file ...]: takes the campaign's blocks (KISAK_SP) of build/x/jool/src into engine/src.
Ancestor = their file without KISAK_SP, theirs = their file, mine = engine/src: `git merge-file` adds only those blocks. Without -w: into build/x/merge and a list of the conflicts."""
import sys,os,re,subprocess
os.chdir(os.path.dirname(os.path.abspath(__file__))+'/..')
J='build/x/jool/src/'; M='engine/src/'; O='build/x/merge/'
def norm(b): return b'\n'.join(l.rstrip(b' \t\r') for l in b.split(b'\n'))
def unif(b):
    r=subprocess.run(['unifdef','-UKISAK_SP','-UKISAK_NX','-UT5_POSIX','-UKISAK_EXPERIMENTAL_SPLITSCREEN','-UKISAK_64BIT'],input=b,capture_output=True); return r.stdout
def keep(b): # theirs with only the campaign's switch left
    r=subprocess.run(['unifdef','-UKISAK_NX','-UT5_POSIX','-UKISAK_EXPERIMENTAL_SPLITSCREEN','-UKISAK_64BIT'],input=b,capture_output=True); return r.stdout
w='-w' in sys.argv; F=[a for a in sys.argv[1:] if a!='-w']
if not F:
    for d,_,fs in os.walk(J):
        for f in fs:
            if f.endswith(('.cpp','.h','.inl','.inc')): F.append(os.path.join(d,f)[len(J):])
tot=0; new=[]; rows=[]
for f in sorted(F):
    t=norm(open(J+f,'rb').read())
    if b'KISAK_SP' not in t: continue
    if not os.path.exists(M+f): new.append((f,t.count(b'\n'))); continue
    raw=open(M+f,'rb').read(); crlf=raw.count(b'\r\n')>raw.count(b'\n')/2
    T=(O if not w else 'build/x/mtmp/')+f; os.makedirs(os.path.dirname(T),exist_ok=True)
    open(T,'wb').write(norm(raw)); open(T+'.a','wb').write(unif(t)); open(T+'.t','wb').write(keep(t))
    r=subprocess.run(['git','merge-file','-L','mine','-L','ancestor','-L','campaign','--diff3',T,T+'.a',T+'.t'],capture_output=True)
    m=open(T,'rb').read(); n=m.count(b'<<<<<<< mine'); tot+=n; os.remove(T+'.a'); os.remove(T+'.t')
    rows.append((n,f,t.count(b'\n#ifdef KISAK_SP')+t.count(b'\n#ifndef KISAK_SP')+t.count(b'\n#if defined(KISAK_SP')))
    if w and n==0: open(M+f,'wb').write(m.replace(b'\n',b'\r\n') if crlf else m)
rows.sort(reverse=True)
print(len(rows),'files,',tot,'conflicts;',sum(1 for r in rows if r[0]==0),'files without any'); print('  '.join('%s:%d/%d'%(f,n,k) for n,f,k in rows if n)); print('new:', '  '.join('%s:%d'%x for x in new))
