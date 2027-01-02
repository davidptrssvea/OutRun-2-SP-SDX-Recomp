"""Local build. Never place the output in a public release."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import hashlib, json, os, shutil, subprocess, sys

# Keep the lexical path supplied by setup. Resolving a junction here would
# feed the long physical path back to the legacy compiler and linker.
src = Path(__file__).absolute().parent
rt = src / 'lindberghrecomp'
work = Path(sys.argv[2]).absolute() if len(sys.argv)>2 else Path.cwd()
prefix = work / 'mingw64' if len(sys.argv)>2 else Path(sys.executable).absolute().parents[1]
bin = prefix / 'bin'
gcc = bin / 'gcc.exe'
gen = work / 'generated'
out = work / 'win64'
game = Path(sys.argv[1]).absolute()
if hashlib.sha256(game.read_bytes()).hexdigest() != '08f8c25f1cfa76f5b413d57eff5a2cb38e875f459ef2d99a6d3ed9a1628f3725':
    raise ValueError('Expected SDX 1.003 Jennifer_VGA')
os.environ['PATH'] = str(bin) + ';' + os.path.join(os.environ['SystemRoot'], 'System32')
os.environ['TMP'] = os.environ['TEMP'] = str(work)
for key in ('GCC_EXEC_PREFIX','LIBRARY_PATH','COMPILER_PATH','C_INCLUDE_PATH','CPATH'):
    os.environ.pop(key, None)
sys.path.insert(0,str(rt))
from tools.recomp.driver import recompile
from tools.recomp.wheel_boards import connect
gen.mkdir(exist_ok=True)
out.mkdir(exist_ok=True)
# GCC otherwise canonicalizes its install path before loading the LTO
# plugin. These translation units and the launcher use no link-time IR.
link = ['-no-canonical-prefixes','-fno-use-linker-plugin']
common = ['-O2','-ffp-contract=off','-I',prefix/'include/SDL2','-I',prefix/'include/AL']
print('Building launcher',flush=True)
subprocess.run([gcc,*link,*common,src/'games/or2/src/launcher.c','-o',out/'OutRun-Launcher.exe',
               '-municode','-mwindows','-static-libgcc','-lSDL2','-lgdi32','-lshell32','-lole32',
               '-lwindowscodecs','-luuid','-lmsimg32'],check=True)
print('Generating local code from your verified ELF', flush=True)
recompile(str(game),str(gen))
with (gen/'recomp_gl_thunks_windows.c').open('wb') as f:
    subprocess.run([sys.executable,'-IB',rt/'tools/gen_gl_thunks.py',gen/'recomp_imports.h',
                    prefix/'include/GL/glew.h'],stdout=f,check=True)
def patch_streamer(text):
    # SDX 1.003. The native gzip loop checks total frame time before
    # every pump. A late render can leave *zero* work for successive
    # ticks, stranding the car at an unloaded fork. Reserve bounded
    # progress in a race. Keep all I/O, allocation, completion and
    # collision transitions in the original loader.
    # Each inflate step emits at most 16 KiB. Only override a timeout
    # until the seat has made bounded progress. Never spin until the file completes.
    entry = 'void L_08122FDE(CPU *c)\n{\n'
    check = 'if ((!c->cf && !c->zf)) goto L_0812308A;'
    pump = 'L_0812304B:\n'
    for marker in (entry,check,pump):
        if text.count(marker)!=1:
            raise ValueError('SDX course loader mismatch: '+marker)
    text = text.replace(entry,entry+'    unsigned or2_pumps=0;\n    extern int or2_stream_yield(unsigned);\n')
    text = text.replace(check, 'if ((!c->cf && !c->zf) && or2_stream_yield(or2_pumps)) goto L_0812308A;')
    return text.replace(pump,pump+'    ++or2_pumps;\n')

for name,(expected,edits) in json.loads((src/'adapt.json').read_text()).items():
    path = gen/name
    text = path.read_text(encoding='utf-8')
    if hashlib.sha256(text.encode()).hexdigest()!=expected:
        raise ValueError('Generator output mismatch: '+name)
    rows = text.splitlines(keepends=True)
    for start,end,parts in reversed(edits):
        old = ''.join(rows[start:end])
        rows[start:end] = [''.join(piece if isinstance(piece,str) else old[slice(*piece)] for piece in parts)]
    if name=='recomp_funcs_0004.c':
        # The two RANDOM tiles share the final offline selection call.
        # Leave the guest RNG call intact to preserve its state for races.
        hits=[i for i,line in enumerate(rows) if '/* 080C2543: mov dword ptr [esp], edx */' in line]
        if len(hits)!=1 or 'wr32((R_esp), R_edx)' not in rows[hits[0]]:
            raise ValueError('SDX music selection mismatch')
        rows[hits[0]]='    {extern unsigned or2_pick_song(unsigned,unsigned); R_edx=or2_pick_song(rd8(R_ebx+32u),R_edx);}\n'+rows[hits[0]]
        # Only the direction test inside Sel_Car_Check_IO, after
        # either shift edge was accepted. Driving and sound balance
        # still see the arcade up/down assignments.
        hits=[i for i,line in enumerate(rows) if '/* 080C68A7: mov dword ptr [esp], 0x8000000 */' in line]
        if len(hits)!=1 or 'wr32((R_esp), 0x8000000u)' not in rows[hits[0]]:
            raise ValueError('SDX paint direction mismatch')
        rows[hits[0]]=rows[hits[0]].replace('0x8000000u','0x4000000u')
    if name=='recomp_funcs_0006.c':
        # After tyre marks, immediately before nlParticleDraw on this revision.
        marker = '    PUSHL(0x080F8B2Fu);'
        text = ''.join(rows)
        if text.count(marker)!=1 or '/* 080F8B2A: call 0x80f66e6 */' not in text:
            raise ValueError('SDX particle draw mismatch')
        # The quad renderer's second argument points at the particle pool.
        # Bracket only its verified draw, leaving all guest arrays untouched.
        draw = [line for line in text.splitlines() if '/* 080F753C: call 0x804c828 */' in line]
        if len(draw)!=1 or 'hle_call(c, HLE_glDrawArrays)' not in draw[0]:
            raise ValueError('SDX particle quad mismatch')
        hook = '    {extern void or2_tyre_quad(unsigned,int);or2_tyre_quad(rd32(R_ebp+12),%d);}'
        text = text.replace(draw[0],(hook%1)+'\n'+draw[0]+'\n'+(hook%0))
        rows = [text.replace(marker,'    {extern void or2_before_particles(void);or2_before_particles();}\n'+marker)]
    if name=='recomp_funcs_0007.c':
        rows = [patch_streamer(''.join(rows))]
    # Wrap only the three operator reads in this verified SDX revision.
    if name=='recomp_funcs_0000.c':
        for pc, sound in {'0805986D':1,'0805988F':0,'080598A6':0}.items():
            hits=[i for i,line in enumerate(rows) if '/* '+pc+':' in line]
            if len(hits)!=1:
                raise ValueError('Missing SDX operator site '+pc)
            rows[hits[0]]+='    { extern unsigned or2_operator_value(unsigned,int); R_eax=or2_operator_value(R_eax,%d); }\n'%sound
    path.write_text(''.join(rows), encoding='utf-8', newline='\n')
connect(gen)
shutil.copyfile(src/'or2_culling.h',gen/'or2_culling.h')
sources = [src/x for x in (src/'objects.txt').read_text().splitlines()] + sorted(gen.glob('*.c'))
if len(sources) != 61:
    raise ValueError('Incorrect translation unit count')
def compile_unit(pair):
    i,path = pair
    obj = work/('unit%d.o'%i)
    cmd = [gcc,*common,'-DRECOMP_GUEST_BASE=1','-DSDL_MAIN_HANDLED','-D_WIN32_WINNT=0x0601',
           '-I',rt/'src/runtime','-I',rt/'pcrecomp/runtime/recomp32_cpu','-I',gen]
    if path.parent==gen:
        cmd += ['-fno-strict-aliasing','-fwrapv','-fno-stack-protector','-U_FORTIFY_SOURCE']
    subprocess.run(cmd+['-c',path,'-o',obj], check=True)
    print('Compiled '+path.name,flush=True)
    return obj

with ThreadPoolExecutor(max_workers=min(6,os.cpu_count() or 2)) as pool:
    objects = list(pool.map(compile_unit,enumerate(sources)))
print('Linking game',flush=True)
subprocess.run([gcc,*link,*objects,'-o',out/'or2.exe','-Wl,--stack,268435456','-static-libgcc',
               '-lSDL2','-ldinput8','-ldxguid','-lz','-lole32','-lwindowscodecs','-lglew32','-lopenal',
               '-lopengl32','-lwinpthread','-lgdi32','-luuid','-lshell32','-lcomdlg32'],check=True)
for name in ['glew32','libgcc_s_seh-1','libopenal-1','libstdc++-6','libwinpthread-1','libz-1','SDL2']:
    shutil.copyfile(bin/(name+'.dll'),out/(name+'.dll'))
shutil.copyfile(rt/'src/runtime/smaa/LICENSE.txt',out/'SMAA-LICENSE.txt')
print('Build complete',flush=True)
