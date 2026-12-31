"""Builds release/Signal21-v<version>.zip from dist, README.txt and CREDITS.txt, and checks what went in."""
import pathlib, re, sys, zipfile
P = pathlib.Path(__file__).resolve().parent.parent
R = P / 'release'
version = re.search(r'kVersion = "([^"]+)"', (P / 'src/patrol.cpp').read_text(encoding='utf-8'))[1]
if not (P / 'dist/Signal21.asi').exists(): (P / 'dist/Signal21.asi').write_bytes((P / 'build/Release/Signal21.asi').read_bytes())
asi = (P / 'dist/Signal21.asi').read_bytes()
if asi != (P / 'build/Release/Signal21.asi').read_bytes(): sys.exit('dist is not the newest build')
files = [(R / n, n) for n in ('README.txt', 'CREDITS.txt')] + [(P / 'dist/Signal21.asi', 'mods/Signal21.asi')]
files += [(f, 'mods/' + f.relative_to(P / 'dist').as_posix()) for f in sorted((P / 'dist/Signal21').rglob('*')) if f.is_file()]
bad = re.compile(rb'(?i)[a-z]:[\\/]+users[\\/]|@gmail|LeonidaPatrol')
for f, name in files:
    d = f.read_bytes()
    if bad.search(d) or bad.search(d.replace(b'\0', b'')): sys.exit(f'personal or old text in {name}')
    if name.endswith('.txt'):
        t = d.decode('ascii')
        if '@@' in t or max(map(len, t.splitlines())) > 80: sys.exit(f'{name}: unfinished or too wide')
        if f'v{version}' not in t and name == 'README.txt': sys.exit('README has another version')
out = R / f'Signal21-v{version}.zip'
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for f, name in files:
        d = f.read_bytes()
        if name.endswith('.txt'): d = d.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
        z.writestr(zipfile.ZipInfo.from_file(f, name), d, zipfile.ZIP_DEFLATED)
print(out.name, len(files), 'files', f'{out.stat().st_size / 1e6:.1f} MB')
