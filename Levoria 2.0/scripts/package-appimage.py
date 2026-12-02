#!/usr/bin/env python3
"""Create a Levoria AppImage from the verified Linux runtime bundle."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--bundle', type=Path, required=True)
p.add_argument('--appimagetool', type=Path, required=True)
p.add_argument('--runtime-file', type=Path, help='Local AppImage type 2 runtime for offline packaging')
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
source = Path(__file__).resolve().parents[1]
output = a.output.resolve()
if output.exists():
    raise SystemExit(f'Refusing to overwrite {output}')
output.parent.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='levoria-appimage-') as scratch:
    appdir = Path(scratch) / 'Levoria.AppDir'
    shutil.copytree(a.bundle, appdir)
    shutil.copy2(source / 'program_info/io.levoria.Levoria_256.png', appdir / 'io.levoria.Levoria.png')
    # Gear Lever prioritizes .DirIcon but drops its extension when copying it.
    # The named PNG and desktop Icon key provide unambiguous icon metadata.
    # appimagetool creates .DirIcon itself, so exclude that alias from SquashFS.
    (appdir / ".appimageignore").write_text(".DirIcon\n")
    shutil.copy2(source / 'packaging/install-appimage-desktop.sh', appdir / 'install-desktop.sh')
    (appdir / 'install-desktop.sh').chmod(0o755)
    (appdir / 'io.levoria.Levoria.desktop').write_text('[Desktop Entry]\nType=Application\nName=Levoria\nComment=Manage and play Minecraft instances\nExec=levoria %U\nIcon=io.levoria.Levoria\nCategories=Game;\nTerminal=false\nStartupWMClass=Levoria\nX-AppImage-Version=2.0.0\nX-AppImage-Name=Levoria\nMimeType=application/x-modrinth-modpack+zip;x-scheme-handler/levoria;\n')
    (appdir / 'AppRun').write_text('''#!/bin/sh
set -eu
LEVORIA_APPDIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
if [ "${1:-}" = "--install-desktop" ]; then
    exec "$LEVORIA_APPDIR/install-desktop.sh"
fi
exec "$LEVORIA_APPDIR/Levoria.sh" "$@"
''')
    (appdir / 'AppRun').chmod(0o755)
    env = dict(os.environ, ARCH='x86_64', APPIMAGE_EXTRACT_AND_RUN='1')
    command = [str(a.appimagetool.resolve()), '--no-appstream', '--exclude-file', str(appdir / '.appimageignore')]
    if a.runtime_file:
        command.extend(['--runtime-file', str(a.runtime_file.resolve())])
    command.extend([str(appdir), str(output)])
    subprocess.run(command, check=True, env=env)
output.chmod(0o755)
output.with_suffix(output.suffix + '.sha256').write_text(f'{hashlib.sha256(output.read_bytes()).hexdigest()}  {output.name}\n')
print(output)
