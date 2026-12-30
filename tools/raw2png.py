# tools/raw2png.py in.raw out.png: a 960x544 picture of the test's own screen
import sys,zlib,struct
d=open(sys.argv[1],'rb').read(); W,H=960,544; rows=b''.join(b'\0'+b''.join(d[(y*W+x)*4:(y*W+x)*4+3] for x in range(W)) for y in range(H))
c=lambda t,b: struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b)); open(sys.argv[2],'wb').write(b'\x89PNG\r\n\x1a\n'+c(b'IHDR',struct.pack('>IIBBBBB',W,H,8,2,0,0,0))+c(b'IDAT',zlib.compress(rows))+c(b'IEND',b''))
