# shaders/embed.py: the compiled programs as build/gxp.h
import os,glob
T=os.path.dirname(os.path.dirname(os.path.abspath(__file__))); L=[l.split()[0] for l in open(T+'/shaders/list.txt') if l.strip()]; o=['// made by shaders/embed.py','#pragma once','struct GxpFile { const char *name; const void *data; };']; t=[]
for n in L:
    d=open(f'{T}/shaders/gxp/{n}.gxp','rb').read(); o.append(f'alignas(16) static const unsigned char gxp_{n}[] = {{{",".join(map(str,d))}}};'); t.append(f'{{ "{n}", gxp_{n} }}')
o.append('static const GxpFile g_gxp[] = { '+', '.join(t)+' };'); s='\n'.join(o)+'\n'; p=T+'/build/gxp.h'
if not os.path.exists(p) or open(p).read()!=s: open(p,'w').write(s)
