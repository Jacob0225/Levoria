#!/usr/bin/env python3
"""Package a MinGW cross-build using native NSIS and checked PE dependencies."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--build', type=Path, required=True)
p.add_argument('--qt', type=Path, required=True)
p.add_argument('--dependencies', type=Path, required=True)
p.add_argument('--toolchain', type=Path, required=True)
p.add_argument('--dependency-sources', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
source = Path(__file__).resolve().parents[1]
stage = a.build.resolve() / 'windows-package'
output = a.output.resolve()
if stage.exists() or output.exists():
    raise SystemExit('Refusing to overwrite an existing staging folder or installer')
subprocess.run(['cmake', '--install', str(a.build), '--component', 'Runtime', '--prefix', str(stage)], check=True)
shutil.copytree(a.build / 'jars', stage / 'jars', dirs_exist_ok=True)
for name in ('platforms', 'imageformats', 'iconengines', 'styles', 'tls'):
    plugins = a.qt / 'plugins' / name
    if plugins.exists():
        shutil.copytree(plugins, stage / name, dirs_exist_ok=True)
(stage / 'sqldrivers').mkdir(exist_ok=True)
shutil.copy2(a.qt / 'plugins/sqldrivers/qsqlite.dll', stage / 'sqldrivers')
(stage / 'qt.conf').write_text('[Paths]\nPrefix=.\nPlugins=.\n')
for name in ('LICENSE', 'COPYING.md', 'README.md', 'RELEASING.md'):
    shutil.copy2(source / name, stage)
shutil.copytree(source / 'program_info/levoria-licenses', stage / 'licenses', dirs_exist_ok=True)
for package in a.dependency_sources.iterdir():
    if package.is_dir():
        for root in package.iterdir():
            if root.is_dir():
                for notice in (*root.glob('LICENSE*'), *root.glob('COPYING*')):
                    if notice.is_file():
                        shutil.copy2(notice, stage / 'licenses' / f'{package.name}-{notice.name}')
for notice in (source / 'libraries/libnbtplusplus').glob('COPYING*'):
    shutil.copy2(notice, stage / 'licenses' / f'libnbtplusplus-{notice.name}')
for package in (a.toolchain / 'share/doc').iterdir():
    notice = package / 'copyright'
    if notice.is_file():
        shutil.copy2(notice, stage / 'licenses' / f'{package.name}-copyright')
qt_licenses = a.qt / 'licenses'
if qt_licenses.exists():
    shutil.copytree(qt_licenses, stage / 'licenses/Qt', dirs_exist_ok=True)

# Windows system DLLs are supplied by the OS. Every other import must resolve.
system = set('ncrypt authz shcore advapi32 avrt bcrypt cfgmgr32 comctl32 comdlg32 crypt32 d2d1 d3d11 d3d9 dcomp dinput8 dnsapi dwmapi dwrite dxgi dxguid gdi32 glu32 imm32 iphlpapi kernel32 mpr msimg32 msvcrt netapi32 ntdll ole32 oleaut32 opengl32 powrprof propsys psapi rpcrt4 secur32 setupapi shell32 shlwapi synchronization ucrtbase user32 userenv usp10 uxtheme version winhttp wininet winmm winspool wintrust ws2_32 wtsapi32'.split())
available = {}
for root in (a.toolchain, a.dependencies, a.qt / 'bin'):
    for dll in root.rglob('*.dll'):
        available[dll.name.lower()] = dll
objdump = a.toolchain / 'bin/x86_64-w64-mingw32-objdump'
pending = [f for f in stage.rglob('*') if f.suffix.lower() in ('.exe', '.dll')]
checked = set()
missing = set()
while pending:
    binary = pending.pop()
    if binary in checked:
        continue
    checked.add(binary)
    details = subprocess.check_output([str(objdump), '-p', str(binary)], text=True)
    for name in re.findall(r'DLL Name:\s*(\S+)', details):
        key = name.lower()
        if key.removesuffix('.dll') in system or key.startswith(('api-ms-win-', 'ext-ms-win-')):
            continue
        if key not in available:
            missing.add(f'{name} required by {binary.name}')
            continue
        target = stage / available[key].name
        if not target.exists():
            shutil.copy2(available[key], target)
            pending.append(target)
if missing:
    raise SystemExit('Unresolved dependencies:\n' + '\n'.join(sorted(missing)))

def relative(path):
    return str(path.relative_to(stage)).replace('/', '\\').replace('$', '$$')

lines = [f'Delete "$INSTDIR\\{relative(f)}"' for f in stage.rglob('*') if f.is_file()]
lines += [f'RMDir "$INSTDIR\\{relative(d)}"' for d in sorted(stage.rglob('*'), key=lambda f: len(f.parts), reverse=True) if d.is_dir()]
lines += ['Delete "$INSTDIR\\uninstall-files.nsh"']
(stage / 'uninstall-files.nsh').write_text('\n'.join(lines) + '\n')
output.parent.mkdir(parents=True, exist_ok=True)
env = dict(os.environ, NSISDIR=str(a.toolchain.resolve() / 'share/nsis'))
subprocess.run([str(a.toolchain / 'bin/makensis'), f'-DSTAGE={stage}', f'-DOUTPUT={output}', f'-DICON={source / "program_info/levoria.ico"}', str(source / 'packaging/levoria-installer.nsi')], check=True, env=env)
output.with_suffix(output.suffix + '.sha256').write_text(f'{hashlib.sha256(output.read_bytes()).hexdigest()}  {output.name}\n')
print(output)
