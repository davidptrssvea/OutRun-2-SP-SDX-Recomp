"""Local build. Never place the output in a public release."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import hashlib, json, os, shutil, subprocess, sys

src = Path(__file__).resolve().parent
rt = src / 'lindberghrecomp'
prefix = Path(sys.executable).resolve().parents[1]
bin = prefix / 'bin'
gcc = bin / 'gcc.exe'
work = Path.cwd()
gen = work / 'generated'
out = work / 'win64'
game = Path(sys.argv[1]).resolve()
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
print('Generating local code from your verified ELF', flush=True)
recompile(str(game),str(gen))
with (gen/'recomp_gl_thunks_windows.c').open('wb') as f:
    subprocess.run([sys.executable,'-IB',rt/'tools/gen_gl_thunks.py',gen/'recomp_imports.h',
                    prefix/'include/GL/glew.h'],stdout=f,check=True)
for name,(expected,edits) in json.loads((src/'adapt.json').read_text()).items():
    path = gen/name
    text = path.read_text(encoding='utf-8')
    if hashlib.sha256(text.encode()).hexdigest()!=expected:
        raise ValueError('Generator output mismatch: '+name)
    rows = text.splitlines(keepends=True)
    for start,end,parts in reversed(edits):
        old = ''.join(rows[start:end])
        rows[start:end] = [''.join(piece if isinstance(piece,str) else old[slice(*piece)] for piece in parts)]
    path.write_text(''.join(rows), encoding='utf-8', newline='\n')
connect(gen)
shutil.copyfile(src/'or2_culling.h',gen/'or2_culling.h')
sources = [src/x for x in (src/'objects.txt').read_text().splitlines()] + sorted(gen.glob('*.c'))
if len(sources) != 61:
    raise ValueError('Incorrect translation unit count')
common = ['-O2','-ffp-contract=off','-I',prefix/'include/SDL2','-I',prefix/'include/AL']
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
print('Linking game and launcher',flush=True)
subprocess.run([gcc,*objects,'-o',out/'or2.exe','-Wl,--stack,268435456','-static-libgcc',
               '-lSDL2','-lz','-lole32','-lwindowscodecs','-lglew32','-lopenal',
               '-lopengl32','-lwinpthread','-lgdi32','-luuid','-lshell32','-lcomdlg32'],check=True)
subprocess.run([gcc,*common,src/'games/or2/src/launcher.c','-o',out/'OutRun-Launcher.exe',
               '-municode','-mwindows','-static-libgcc','-lSDL2','-lgdi32','-lshell32','-lole32',
               '-lwindowscodecs','-luuid','-lmsimg32'],check=True)
for name in ['glew32','libgcc_s_seh-1','libopenal-1','libstdc++-6','libwinpthread-1','libz-1','SDL2']:
    shutil.copyfile(bin/(name+'.dll'),out/(name+'.dll'))
shutil.copyfile(rt/'src/runtime/smaa/LICENSE.txt',out/'SMAA-LICENSE.txt')
print('Build complete',flush=True)
