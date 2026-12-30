#!/usr/bin/env python3
"""Builds the engine for the Vita: only what changed, then build/blackops.vpk.   tools/build.py [-j N] [-O3 path-regex] [-k]"""
import json,os,re,subprocess,sys,shlex,hashlib,glob,struct,concurrent.futures as cf
T=os.path.dirname(os.path.dirname(os.path.abspath(__file__))); R=T+'/engine'; V=os.path.expanduser('~/vitasdk'); S=V+'/arm-vita-eabi'; B=T+'/build'; O=B+'/obj'
ALIGN='--align' in sys.argv # a build that reports accesses off their alignment (vita/align.cpp), in build/align
if ALIGN: LIST=B; B=T+'/build/align'; O=B+'/obj'; os.makedirs(O,exist_ok=True)
else: LIST=B
COUNT='--count' in sys.argv # a build that counts how often each piece of code runs (vita/count.cpp), in build/count; tools/count.sh runs it
if COUNT: B=T+'/build/count'; O=B+'/obj'; os.makedirs(O,exist_ok=True)
jobs=int(sys.argv[sys.argv.index('-j')+1]) if '-j' in sys.argv else 9
C=f"""-target armv7a-none-eabihf -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -fno-short-enums -fsigned-char -D__vita__ -D__VITA__ --sysroot={S} -O2
 -ffunction-sections -fdata-sections -femulated-tls -fno-exceptions -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-pic -ffp-contract=off -gline-tables-only -fmacro-prefix-map={T}/=""".split()
CXX=f"-nostdinc++ -isystem {S}/include/c++/15.2.0 -isystem {S}/include/c++/15.2.0/arm-vita-eabi -fno-rtti".split()
SKIP=re.compile(r'/src/native/native_(?!posix)|/src/web/d3d9/|/src/web/web_sound|/src/CMakeFiles')
def flags(e):
    out=[]; skip=False
    for a in shlex.split(e['command'].replace('@ENGINE@',R))[1:]:
        if skip: skip=False; continue
        if a in('-o','-arch','-isystem'): skip=True; continue
        if a=='-c' or a==e['file'].replace('@ENGINE@',R) or a.startswith(('-m32','-msse','-mavx','-mfpmath','-malign','-mlong-double','-stdlib','-O','-g','-D_TIME_BITS','-D_FILE_OFF')): continue
        out.append(a)
    return out
units=[]
for e in json.load(open(T+'/tools/units.json')):
    f=e['file'].replace('@ENGINE@',R)
    if SKIP.search(f): continue
    units.append((f,flags(e)))
# files compiled as one, so that the small functions they call in each other can be put in place
UNITY={'script':['clientscript/cscr_memorytree','clientscript/cscr_stringlist','clientscript/cscr_variable','clientscript/cscr_vm'],
 'trace':['universal/com_math','qcommon/cm_trace','qcommon/cm_world','qcommon/cm_test','qcommon/cm_staticmodel','qcommon/cm_tracebox','qcommon/cm_mesh','server/sv_world'],
 'anim':['xanim/dobj_skel','xanim/dobj','xanim/dobj_utils','xanim/xanim','xanim/xanim_calc','xanim/xanim_clientnotify','xanim/xmodel_utils'],
 'gjk':['physics/phys_gjk','physics/phys_gjk_collision_detection','physics/phys_gjk_sep_dir']}
os.makedirs(T+'/build/unity',exist_ok=True)
subprocess.run([sys.executable,T+'/shaders/embed.py'],check=True) # build/gxp.h, written only when a program changed
for name,files in UNITY.items():
    files=[f'{R}/src/{f}.cpp' for f in files]; fl=next(u[1] for u in units if u[0]==files[0]); n=len(units); units=[u for u in units if u[0] not in files]; assert n-len(units)==len(files),name
    p=f'{T}/build/unity/{name}.cpp'; text=''.join(f'#include "{f}"\n' for f in files)
    if not os.path.exists(p) or open(p).read()!=text: open(p,'w').write(text)
    units.insert(0,(p,fl))
eng=next(u[1] for u in units if u[0].endswith('/src/web/web_main.cpp'))
if ALIGN: C+=['-fsanitize=alignment','-DVITA_ALIGN']
else: C+=['-DVITA_FAST','-mllvm','-arm-load-store-opt=false'] # no word loads joined into pairs and blocks: those fault on a Vita at odd addresses, which script code and the memory manager use (about 2000 places, no speed to speak of)
PROF=T+'/tools/kino.profdata' # what the counting build saw on Kino: hot code is kept together, inlined and laid out for the way it runs
if not COUNT and not ALIGN and os.path.exists(PROF) and '--noprof' not in sys.argv: C+=['-fprofile-use='+PROF,'-Wno-profile-instr-unprofiled','-Wno-profile-instr-out-of-date','-Wno-backend-plugin','-DVITA_PROF='+hashlib.md5(open(PROF,'rb').read()).hexdigest()[:8]]
if COUNT: C+=['-fprofile-generate','-mllvm','-disable-vp=true','-DVITA_COUNT']
units+=[(f,eng) for f in sorted(glob.glob(T+'/vita/*.cpp')+glob.glob(R+'/src/dec20/*.cpp'))]
units+=[(R+'/src/game_sp/'+f,eng) for f in ('actor_human_sp.cpp','g_scr_sp_campaign.cpp') if os.path.exists(R+'/src/game_sp/'+f)] # the campaign's own
units+=[(R+'/src/cgame/'+f,eng) for f in ('cg_sp_objectives.cpp',) if os.path.exists(R+'/src/cgame/'+f)]
units+=[(f,['-std=gnu11','-D_GNU_SOURCE']) for f in sorted(glob.glob(T+'/net/*.c'))]
def one(u):
    f,fl=u; cpp=not f.endswith('.c'); o=O+'/'+os.path.relpath(f,T)+'.o'; d=o[:-2]+'.d'
    extra=open(T+'/tools/flags.txt').read().split('\n') if os.path.exists(T+'/tools/flags.txt') else []
    more=[x for l in extra if '\t' in l and re.search(l.split('\t')[0],f) for x in l.split('\t')[1].split()]
    cmd=['clang++' if cpp else 'clang',*C,*(CXX if cpp else []),*fl,*more,'-isystem',S+'/include','-ferror-limit='+os.environ.get('ERRORS','20'),'-MMD','-MF',d,'-c',f,'-o',o]
    h=hashlib.md5(' '.join(cmd).encode()).hexdigest()
    try:
        t=os.path.getmtime(o)
        if open(o+'.h').read()==h and all(os.path.getmtime(p)<=t for p in open(d).read().replace('\\\n',' ').split(':',1)[1].split()): return o,0,'',False
    except (OSError,IndexError): pass
    os.makedirs(os.path.dirname(o),exist_ok=True); p=subprocess.run(cmd,capture_output=True,text=True,cwd=T)
    if p.returncode==0: open(o+'.h','w').write(h)
    elif os.path.exists(o): os.remove(o)
    return o,p.returncode,p.stderr,True
objs=[]; bad=0; n=0
with cf.ThreadPoolExecutor(jobs) as x:
    for o,rc,err,did in x.map(one,units):
        objs.append(o); n+=did
        if rc: bad+=1; print('FAILED',os.path.relpath(o,O)); print('\n'.join(l for l in err.splitlines() if 'error:' in l)[:int(os.environ.get('ERRCHARS','900'))])
print(f'{n} compiled, {bad} failed, {len(objs)} files')
if bad and '-k' not in sys.argv: sys.exit(1)
if '--objects' in sys.argv: sys.exit(0) # only to see whether it compiles; build/blackops.vpk stays as it is
open(B+'/objs.rsp','w').write('\n'.join(o for o in objs if os.path.exists(o)))
def do(*c,**k):
    p=subprocess.run(c,capture_output=True,text=True,**k)
    if p.returncode: print(' '.join(c)[:200]); print('\n'.join(l[-300:] for l in (p.stderr+p.stdout).splitlines() if 'variable-size enums' not in l)[-5000:]); sys.exit(1)
    return p.stdout
W=[f'-Wl,--wrap={w}' for w in 'fopen remove rename printf vprintf fprintf vfprintf puts putchar fputs fputc fwrite fflush fclose'.split()]+(['-Wl,--defsym=__real_fopen64=fopen']+[f'-Wl,--wrap={w}' for w in 'memset memcpy memmove memcmp strcmp vsnprintf malloc pthread_mutex_lock pthread_cond_signal pthread_cond_wait vita_now_us sceKernelDelayThread __emutls_get_address'.split()] if COUNT else [])
LINK=[V+'/bin/arm-vita-eabi-g++','-Wl,-q','-Wl,-z,nocopyreloc','-Wl,--gc-sections','-Wl,--no-enum-size-warning','-Wl,-u,vita_pad','-o',B+'/blackops.elf','@'+B+'/objs.rsp',B+'/pad.o',*W,f'-Wl,-Map={B}/blackops.map',
   '-lSceAppMgr_stub','-lSceAudio_stub','-lSceAppUtil_stub','-lSceCommonDialog_stub','-lSceNet_stub','-lSceNetCtl_stub','-lScePower_stub','-lSceDisplay_stub','-lSceCtrl_stub','-lSceTouch_stub','-lSceSysmodule_stub','-lSceAvPlayer_stub','-lSceGxm_stub','-lpthread','-lm','-lstdc++']
def unhint(path):
    """NEON loads and stores with an alignment promise (":64]", ":128]") fault on a real Vita when the address breaks it, never
    in the emulator, and the engine's PC structures break it: the promise is taken out of each one (same speed)."""
    e=bytearray(open(path,'rb').read()); so,=struct.unpack_from('<I',e,32); n,=struct.unpack_from('<H',e,48); sec=[struct.unpack_from('<10I',e,so+40*i) for i in range(n)]; sec=[x for x in sec if x[2]&4 and x[1]==1]
    count=0
    for l in do(V+'/bin/arm-vita-eabi-objdump','-d',path).splitlines():
        m=re.match(r'^([0-9a-f]+):\t([0-9a-f]{4}) ([0-9a-f]{4})\s+\tv(ld|st)[1-4]\S*\t.*:\d+\]',l)
        if not m: continue
        a=int(m[1],16); x=next(x for x in sec if x[3]<=a<x[3]+x[5]); o=a-x[3]+x[4]; h1,h2=struct.unpack_from('<HH',e,o); assert (h1,h2)==(int(m[2],16),int(m[3],16)) and h1>>8==0xF9
        h2&=~(0x30 if not h1&0x80 or (h2>>10&3)==2 else 0x10); struct.pack_into('<HH',e,o,h1,h2); count+=1
    open(path,'wb').write(e); f=''; left=0
    for l in do(V+'/bin/arm-vita-eabi-objdump','-d',path).splitlines():
        if l.endswith('>:'): f=l
        elif 'memcpy' not in f and re.search(r'\tv(ld|st)[1-4]\S*\t.*:\d+\]',l): left+=1; print(f,l) # memcpy aligns its target itself
    print(count,'alignment promises taken out,',left,'left'); assert not left
# the Vita tools put their own data between the program and its variables: bytes are added until it fits
stamp=int(hashlib.md5(repr([(o,os.path.getsize(o),int(os.path.getmtime(o))) for o in objs if os.path.exists(o)]).encode()).hexdigest()[:8],16) # a checkpoint on the card belongs to the program that wrote it
for pad in (0,8192,16384,24576,32768,40960,49152,57344):
    do(V+'/bin/arm-vita-eabi-gcc','-c','-x','c','-','-o',B+'/pad.o',input=f'__attribute__((used,section(".rodata.vita_pad"))) const char vita_pad[{pad+4}]={{1}}; const unsigned g_vitaBuild={stamp}u;')
    do(*LINK); do(V+'/bin/arm-vita-eabi-strip','-g',B+'/blackops.elf','-o',B+'/blackops.strip.elf')
    p=subprocess.run([V+'/bin/vita-elf-create',B+'/blackops.strip.elf',B+'/blackops.velf'],capture_output=True,text=True)
    if p.returncode==0: break
    if 'Cannot allocate' not in p.stderr+p.stdout: print((p.stderr+p.stdout)[-3000:]); sys.exit(1)
else: sys.exit('no padding was enough')
unhint(B+'/blackops.elf'); do(V+'/bin/arm-vita-eabi-strip','-g',B+'/blackops.elf','-o',B+'/blackops.strip.elf'); do(V+'/bin/vita-elf-create',B+'/blackops.strip.elf',B+'/blackops.velf')
print(do(V+'/bin/arm-vita-eabi-size',B+'/blackops.elf').splitlines()[1])
do(V+'/bin/vita-make-fself','-c',B+'/blackops.velf',B+'/eboot.bin')
do(V+'/bin/vita-mksfoex','-s','TITLE_ID=BOVW00001','-s','APP_VER=01.00','-d','ATTRIBUTE2=12','Black Ops test',B+'/param.sfo')
art=[x for d,_,n in os.walk(T+'/build/sce_sys') for k in n for x in ('-a',d+'/'+k+'='+os.path.relpath(d+'/'+k,T+'/build'))] # bake/art.sh: the bubble and the start screen
do(V+'/bin/vita-pack-vpk','-s',B+'/param.sfo','-b',B+'/eboot.bin',*art,B+'/blackops.vpk'); print(os.path.relpath(B,T)+'/blackops.vpk',os.path.getsize(B+'/blackops.vpk')>>10,'KB')
