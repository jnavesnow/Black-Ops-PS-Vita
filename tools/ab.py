#!/usr/bin/env python3
"""tools/ab.py <log>...: sums the BO1_SVAB lines (engine steps with the masked options off / on, mixed at random in one run) over the windows with 15 or more zombies."""
import json,re,sys
for f in sys.argv[1:]:
    t={'off':{},'on':{}}; n={'off':0,'on':0}; med={'off':[],'on':[]}
    for l in open(f,errors='replace'):
        m=re.search(r'BO1_SVAB (\{.*\})',l)
        if not m: continue
        d=json.loads(m[1])
        if d['actors']<15: continue
        for a in t:
            k=d[a]['n']; n[a]+=k; med[a].append(d[a]['p50'])
            for c,v in d[a].items():
                if c not in('n','p50'): t[a][c]=t[a].get(c,0)+v*k
    if not n['off'] or not n['on']: print(f,'no A/B lines with 15 zombies'); continue
    print(f,'steps',n,'median of p50: off %.2f on %.2f'%tuple(sorted(med[a])[len(med[a])//2] for a in('off','on')))
    print('  '+'  '.join('%s %.2f>%.2f'%(c,t['off'][c]/n['off'],t['on'].get(c,0)/n['on']) for c in t['off'] if t['off'][c]/n['off']>=.05))
