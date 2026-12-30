#!/usr/bin/env python3
"""tools/black.py pictures...: upright black rectangles with sharp edges in screen pictures (a thing drawn without its picture). Prints file, x, y, width, height."""
import sys,subprocess,os,struct,tempfile
for f in sys.argv[1:]:
    t=tempfile.mktemp('.bmp'); subprocess.run(['sips','-Z','960','-s','format','bmp',f,'--out',t],capture_output=True); d=open(t,'rb').read(); os.remove(t)
    at,=struct.unpack_from('<I',d,10); w,h=struct.unpack_from('<ii',d,18); bpp=struct.unpack_from('<H',d,28)[0]//8; up=h>0; h=abs(h); row=(w*bpp+3)&~3
    P=lambda x,y: max(d[at+(h-1-y if up else y)*row+x*bpp+k] for k in range(3)); done=set()
    for y in range(24,h-14):
        for x in range(4,w-14):
            if (x,y) in done or P(x,y)>4 or P(x-2,y)<14 or P(x,y-2)<14: continue
            e=x
            while e<w-3 and P(e,y)<=4: e+=1
            b=y
            while b<h-3 and P(x+1,b)<=4 and P(e-2,b)<=4: b+=1
            if not(8<=e-x<=140 and 8<=b-y<=140): continue
            edge=[P(x-2,q)>=14 for q in range(y,b)]+[P(e+1,q)>=14 for q in range(y,b)]+[P(q,y-2)>=14 for q in range(x,e)]+[P(q,b+1)>=14 for q in range(x,e)]; full=all(P(q,r)<=5 for q in range(x+1,e-1,2) for r in range(y+1,b-1,2))
            if full and sum(edge)>0.9*len(edge): print(os.path.basename(f),x,y,e-x,b-y); done|={(q,r) for q in range(x,e) for r in range(y,b)}
