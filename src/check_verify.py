"""Run against compiled SetupHost.exe, without selecting or changing a game dump."""
from pathlib import Path
import tempfile, hashlib, subprocess, sys, shutil

with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    kit = root / 'kit'
    kit.mkdir()
    host = kit / 'SetupHost.exe'
    shutil.copyfile(sys.argv[1], host)
    src = root / 'Input files' / 'Jennifer'
    shader = src / 'shader/fs/ps_speedblur.fp'
    shader.parent.mkdir(parents=True)
    mixed = src / 'shader/vs/vs_test3.vp'
    mixed.parent.mkdir()
    binary = src / 'data.bin'
    elf = src / 'Jennifer_VGA'
    elf.write_bytes(b'placeholder\n')
    binary.write_bytes(b'other\n')
    original = b'alpha\r\nbeta\r\nend'
    shader.write_bytes(original)
    mixed.write_bytes(b''.join(b'line\r\n' if n in (50,58,65,*range(85,96)) else b'line\n' for n in range(1,105)))
    # An isolated fixture, including the production manifest's row-count check.
    for i in range(2059):
        (src / str(i)).touch()
    def row(f):
        data = f.read_bytes()
        return f'{hashlib.sha256(data).hexdigest()} {len(data)} {f.relative_to(src).as_posix()}\n'
    (kit/'game.lock').write_text(''.join(row(f) for f in src.rglob('*') if f.is_file()))
    def check(code, text):
        result = subprocess.run([host,'--check',src], cwd=kit, capture_output=True, timeout=60)
        output = result.stdout + result.stderr
        assert result.returncode == code and text in output, output
        assert not (kit/'Local').exists()
    check(0,b'Original files verified')
    mixed.write_bytes(mixed.read_bytes().replace(b'\r\n',b'\n'))
    for data in (b'alpha\nbeta\nend',b'alpha\rbeta\rend',b'alpha\r\nbeta\nend'):
        shader.write_bytes(data)
        check(0,b'2 shader files')
        assert shader.read_bytes() == data
    for data in (original+b'\n',original[1:],b'Alpha\r\nbeta\r\nend',b'\xef\xbb\xbf'+original,
                 b'alpha\n\nbeta\nend',b'alpha\nbeta \nend',b'alpha\nbeta\x00end'):
        shader.write_bytes(data)
        check(1,b'Wrong file: shader/fs/ps_speedblur.fp')
    shader.unlink()
    check(1,b'Missing shader/fs/ps_speedblur.fp')
    shader.write_bytes(original)
    binary.write_bytes(b'other\r\n')
    check(1,b'Wrong file: data.bin')
    elf.write_bytes(b'placeholder\r\n')
    check(1,b'Unsupported revision')
    print('14 verification cases passed')
