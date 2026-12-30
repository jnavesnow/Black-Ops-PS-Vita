#!/usr/bin/env python3
# tools/wav.py <record.raw> <out.wav>: wraps a recording of the mixer (vita_record) and says how loud each second is, how often it is at the limit, and how far apart left and right are
import sys,array,wave,math
a=array.array('h'); a.frombytes(open(sys.argv[1],'rb').read()); w=wave.open(sys.argv[2],'wb'); w.setparams((2,2,48000,0,'NONE','')); w.writeframes(a.tobytes()); w.close()
for s in range(0,len(a)//96000):
    b=a[s*96000:(s+1)*96000:1]; l=b[0::2]; r=b[1::2]; f=lambda x: 20*math.log10(max(1e-5,math.sqrt(sum(v*v for v in x[::4])/(len(x)/4))/32768))
    j=max(abs(l[i+1]-l[i]) for i in range(0,len(l)-1)); print('%3d s  left %6.1f dB  right %6.1f dB  peak %5d  at the limit %d  largest jump %d'%(s,f(l),f(r),max(max(b),-min(b)),sum(1 for v in b if abs(v)>=32767),j))
