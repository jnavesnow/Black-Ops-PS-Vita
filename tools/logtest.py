#!/usr/bin/env python3
"""tools/logtest.py <file>: checks the lines of vita/log.cpp's stress test (args.txt "logtest"): each of 4 x 20,000 there once, whole, in order."""
import re,sys
A='abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijkl'
for p in sys.argv[1:]:
    nxt=[0]*4; good=bad=order=0
    for l in open(p,errors='replace'):
        l=l.rstrip('\n')
        if l.startswith('VITA'): continue
        m=re.fullmatch(r'LT ([0-3]) (\d{5}) ([a-z]*)',l)
        if not m or m[3]!=A[:int(m[2])*7%90]: bad+=1; continue
        t,i=int(m[1]),int(m[2]); order+=i!=nxt[t]; nxt[t]=i+1; good+=1
    print(p,'whole lines',good,'of 80000, broken',bad,'gaps',order)
