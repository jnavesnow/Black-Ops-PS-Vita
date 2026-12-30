#!/usr/bin/env python3
"""tools/spfuncs.py <name.cpp> ...: functions of build/x/v1/<name>.t (theirs with the campaign): new to my engine, or changed by the campaign (against .a). -p NAME prints one from .t; -d NAME the change."""
import sys,os,re,glob,difflib
V='build/x/v1/'
def split(p):
    L=open(p,encoding='latin-1').read().split('\n'); F={}; order=[]; i=0; start=0
    while i<len(L):
        l=L[i]
        if l.startswith('{') or (re.match(r'^[A-Za-z_].*\)\s*(const)?\s*\{',l)) :
            # header: back to the last line that is blank, '}' or a directive
            h=i
            while h>0 and L[h-1].strip() and not L[h-1].startswith(('}','#','//')) and not L[h-1].endswith(';') : h-=1
            head=' '.join(L[h:i+1]).split('{')[0]
            e=i
            if not (l.rstrip().endswith('}') and l.count('{')==l.count('}')):
                e=i+1
                while e<len(L) and not L[e].startswith('}'): e+=1
            m=re.search(r'([A-Za-z_][\w:~]*)\s*\([^()]*(\([^()]*\)[^()]*)*\)\s*(const)?\s*$',head)
            if m and not re.match(r'\s*(struct|enum|union|class|extern|namespace)\b',head) and '=' not in head.split('(')[0]:
                n=m.group(1); c=h
                while c>0 and L[c-1].startswith('//'): c-=1
                k=n
                while k in F: k+="'"
                F[k]=(c,h,e,L[c:e+1]); order.append(k)
            i=e
        i+=1
    return F,order
def names():
    N=set()
    for p in glob.glob('engine/src/**/*.cpp',recursive=True)+glob.glob('engine/src/**/*.inl',recursive=True):
        for m in re.finditer(r'^[A-Za-z_][^;{}=\n]*?\b([A-Za-z_][\w:]*)\s*\(',open(p,encoding='latin-1').read(),re.M): N.add(m.group(1))
    return N
if __name__=='__main__':
    a=sys.argv[1:]; mode=None
    if a[0] in('-p','-d'): mode=a[0]; want=a[1]; a=a[2:]
    if not mode: N=names()
    for f in a:
        T,o=split(V+f+'.t'); A,_=split(V+f+'.a')
        if mode=='-p':
            if want in T: print('\n'.join(T[want][3]))
            continue
        if mode=='-d':
            if want in T: print('\n'.join(difflib.unified_diff(A.get(want,(0,0,0,[]))[3],T[want][3],lineterm='',n=2)))
            continue
        new=[k for k in o if k not in A]; ch=[k for k in o if k in A and [x.strip() for x in A[k][3] if x.strip()]!=[x.strip() for x in T[k][3] if x.strip()]]
        print('==',f); print(' new:','  '.join('%s%s:%d'%(k,'(=mine)' if k in N else '',len(T[k][3])) for k in new))
        print(' changed:','  '.join('%s:%d/%d'%(k,sum(1 for x in difflib.ndiff(A[k][3],T[k][3]) if x[0] in '+-'),len(T[k][3])) for k in ch))
