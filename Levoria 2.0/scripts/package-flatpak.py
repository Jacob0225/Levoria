#!/usr/bin/env python3
"""Build a single-file Flatpak from a Linux bundle, without modifying user installations."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--bundle', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--runtime-version', default='25.08')
a = p.parse_args()
source = Path(__file__).resolve().parents[1]
output = a.output.resolve()
if output.exists(): raise SystemExit(f'Refusing to overwrite {output}')
output.parent.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='levoria-flatpak-') as scratch:
    build = Path(scratch) / 'build'
    repo = Path(scratch) / 'repo'
    subprocess.run(['flatpak', 'build-init', '--arch=x86_64', str(build), 'io.levoria.Levoria', 'org.freedesktop.Sdk', 'org.freedesktop.Platform', a.runtime_version], check=True)
    files = build / 'files'
    shutil.copytree(a.bundle, files / 'lib/levoria')
    (files / 'bin').mkdir()
    entry = files / 'bin/levoria'
    entry.write_text('#!/bin/sh\nexec /app/lib/levoria/Levoria.sh "$@"\n')
    entry.chmod(0o755)
    desktop = files / 'share/applications/io.levoria.Levoria.desktop'
    desktop.parent.mkdir(parents=True)
    desktop.write_text('[Desktop Entry]\nType=Application\nName=Levoria\nComment=Manage and play Minecraft instances\nExec=levoria %U\nIcon=io.levoria.Levoria\nCategories=Game;\nTerminal=false\nStartupWMClass=Levoria\nMimeType=application/x-modrinth-modpack+zip;x-scheme-handler/levoria;\n')
    icon = files / 'share/icons/hicolor/256x256/apps/io.levoria.Levoria.png'
    icon.parent.mkdir(parents=True)
    shutil.copy2(source / 'program_info/io.levoria.Levoria_256.png', icon)
    # Network includes the loopback browser sign-in callback and game networking.
    # Imported instances are chosen with the desktop file portal; app data stays private.
    subprocess.run(['flatpak', 'build-finish', '--command=levoria', '--share=network', '--share=ipc', '--socket=wayland', '--socket=fallback-x11', '--socket=pulseaudio', '--device=dri', '--talk-name=org.freedesktop.portal.Desktop', '--talk-name=org.freedesktop.Flatpak', str(build)], check=True)
    subprocess.run(['flatpak', 'build-export', '--arch=x86_64', str(repo), str(build), 'stable'], check=True)
    subprocess.run(['flatpak', 'build-bundle', '--arch=x86_64', '--runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo', str(repo), str(output), 'io.levoria.Levoria', 'stable'], check=True)
output.with_suffix(output.suffix + '.sha256').write_text(f'{hashlib.sha256(output.read_bytes()).hexdigest()}  {output.name}\n')
print(output)
