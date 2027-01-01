"""Package reviewed files only. Run on Windows from a checkout with Python 3.10+."""
from pathlib import Path
import hashlib, os, re, shutil, subprocess, tempfile, zipfile

root = Path(__file__).resolve().parent
listing = root / 'release.lock'
dist = root / 'dist'
version = '0.8.0-rc7'
def require(ok, message):
    if not ok:
        raise SystemExit(message)
def digest(data):
    return hashlib.sha256(data).hexdigest()

def validate():
    approved = {}
    # Use the verified manifest as a denylist even if an original file
    # is renamed to an approved text extension.
    manifest = root / 'game.lock'
    require(manifest.resolve() == manifest and digest(manifest.read_bytes()) ==
            '6b8ec6a47c8a79f0c38da19f5e6e45442a90316a4092109ab23412bebfc56c67', 'Unrecognized SDX game manifest')
    rows = [line.split(' ', 2) for line in manifest.read_text(encoding='ascii').splitlines()]
    require(len(rows) == 2063, 'Incomplete SDX manifest')
    originals = {h for h, size, path in rows if int(size) > 0}
    paths = {path.lower().replace(chr(92), '/') for h, size, path in rows}
    reserved = {'local','generated','test','tests','backup','backups','win64','qamenu',
                'original','custom radio','time attack','photos','disk0','disk1','dist'}
    require(not listing.is_symlink(), 'Linked manifest')
    for line in listing.read_text(encoding='ascii').splitlines():
        checksum, name = line.split(' ', 1)
        require(re.fullmatch(r'[a-zA-Z0-9_./-]+', name) and not name.startswith('/') and
                not set(name.lower().split('/')) & (reserved | {'..','.'}) and
                name.lower() not in {x.lower() for x in approved}, 'Unsafe member '+name)
        path = root / name
        require(path.resolve()==path and path.is_file(), 'Missing or linked member '+name)
        require(path.suffix in {'.md','.txt','.cmd','.py','.cs','.c','.cpp','.h','.json','.lock'} or
                path.name in {'LICENSE','.gitignore','.gitattributes'} or name=='SetupHost.exe.config', 'Unexpected type '+name)
        require(not path.name.lower().startswith(('recomp_funcs_','recomp_symbols','recomp_imports','recomp_gl_thunks','recomp_plt')),name)
        data = path.read_bytes()
        require(checksum not in originals and name.lower() not in paths, 'Original game file '+name)
        require(digest(data)==checksum,'Review changes and update release.lock for '+name)
        text = data.decode('utf-8')
        require('\x00' not in text and not data.startswith((b'MZ',b'\x7fELF')),'Binary file '+name)
        require(not re.search(r'(?i)[a-z]:[\\/](users|emulatorer)[\\/]',text),'Private paths in '+name)
        approved[name] = data
    approved['release.lock']=listing.read_bytes()
    return approved

def write(kind, files):
    name = 'SDX-'+kind+'-'+version
    target = dist/(name+'.zip')
    with zipfile.ZipFile(target,'w',zipfile.ZIP_DEFLATED,compresslevel=9) as z:
        for path,data in sorted(files.items()):
            z.writestr('SDX-RC7/'+path,data)
    with zipfile.ZipFile(target) as z:
        require(z.testzip() is None and len(z.infolist())==len(files),'ZIP failed')
        for path,data in files.items():
            require(z.read('SDX-RC7/'+path)==data,'Member verification failed')
    print(target.name,len(files),'entries',target.stat().st_size,'bytes')
    return digest(target.read_bytes())+'  '+target.name+'\n'

if __name__=='__main__':
    files=validate()
    dist.mkdir(exist_ok=True)
    require(dist.resolve()==dist,'Invalid output folder')
    sums=write('Source',files)
    gcc = os.environ.get('SDX_GCC') or shutil.which('gcc.exe')
    require(gcc and Path(gcc).is_file(),'Set SDX_GCC to MinGW-w64 gcc.exe')
    gcc = Path(gcc).resolve()
    env = dict(os.environ, PATH=str(gcc.parent)+os.pathsep+os.environ['PATH'])
    with tempfile.TemporaryDirectory() as d:
        tree=Path(d)
        for f in ('src/ffb_lab.c','src/games/or2/src/coast.h','src/wheel_input.h','src/lindberghrecomp/src/runtime/or2_direct.h'):
            (tree/f).parent.mkdir(parents=True,exist_ok=True)
            (tree/f).write_bytes(files[f])
        # Static SDL2, Windows libraries only. These two smoke tests never open a wheel.
        lab=tree/'FFB-Lab.exe'
        subprocess.run([gcc,'-Os','-s','-static','-mwindows','-std=c11','-Werror=implicit-function-declaration',
               '-I',gcc.parent.parent/'include','src/ffb_lab.c','-o',lab,'-lSDL2','-lm','-lkernel32','-luser32',
               '-lgdi32','-lwinmm','-limm32','-lole32','-loleaut32','-lversion','-luuid','-ladvapi32',
               '-lsetupapi','-lshell32','-ldinput8','-ldxguid'],cwd=tree,env=env,check=True)
        for mode in ('--self-test','--check-ui','--check-scan'):
            subprocess.run([lab,mode],cwd=tree,env=env,check=True,timeout=60)
        files['FFB-Lab.exe']=lab.read_bytes()
    sums+=write('FFB-Lab-win64',{n:files[n] for n in ('FFB-Lab.exe','Scan-Inputs.cmd','FFB-LAB.txt','SDL2-LICENSE.txt','THIRD-PARTY.txt','NOTICE.md')})
    with tempfile.TemporaryDirectory() as d:
        tree=Path(d)
        # Rebuild from the approved text in an empty location. Do not copy
        # any existing EXE, compiled game, executable resource or game data.
        for f in ('Kit.cs','Setup.cs','Updates.cs','portable_path.h','entry.c'):
            (tree/f).write_bytes(files['src/'+f])
        csc=Path(os.environ['SystemRoot'])/'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
        subprocess.run([csc,'/noconfig','/nologo','/target:winexe','/platform:x64','/optimize+',
                        '/codepage:65001','/out:SetupHost.exe','/r:System.dll','/r:System.Core.dll',
                        '/r:System.Windows.Forms.dll','/r:System.Drawing.dll','/r:System.IO.Compression.dll','/r:System.Runtime.Serialization.dll','/r:System.Xml.dll','Kit.cs','Setup.cs','Updates.cs'],
                       cwd=tree,check=True)
        compiler = os.environ.get('SDX_GCC') or shutil.which('gcc.exe')
        require(compiler and Path(compiler).is_file(),
                'Set SDX_GCC to the path of a MinGW-w64 x64 gcc.exe')
        gcc = Path(compiler).resolve()
        env = dict(os.environ, PATH=str(gcc.parent)+os.pathsep+os.environ['PATH'])
        subprocess.run([gcc,'-m64','-Os','-s','-municode','-mwindows','-static-libgcc',
                        'entry.c','-o','Start.exe','-lole32','-luuid'],cwd=tree,env=env,check=True)
        for f in ('Start.exe','SetupHost.exe'):
            files[f]=(tree/f).read_bytes()
    sums+=write('Portable-win64',files)
    with tempfile.TemporaryDirectory() as d:
        tree=Path(d)
        (tree/'game.lock').write_bytes(files['game.lock'])
        for f in ('Kit.cs','Setup.cs','Updates.cs','check_updates.cs'):
            (tree/f).write_bytes(files['src/'+f])
        subprocess.run([csc,'/noconfig','/nologo','/target:exe','/platform:x64','/optimize+',
                        '/codepage:65001','/out:UpdateChecks.exe','/main:UpdateChecks','/r:System.dll',
                        '/r:System.Core.dll','/r:System.Windows.Forms.dll','/r:System.Drawing.dll',
                        '/r:System.IO.Compression.dll','/r:System.Runtime.Serialization.dll','/r:System.Xml.dll',
                        'Kit.cs','Setup.cs','Updates.cs','check_updates.cs'],cwd=tree,check=True)
        subprocess.run([tree/'UpdateChecks.exe',dist/('SDX-Portable-win64-'+version+'.zip')],
                       cwd=tree,check=True,timeout=60)
    (dist/('SHA256SUMS-'+version+'.txt')).write_text(sums,encoding='ascii')
