#!/usr/bin/env python3
"""Bundle a locally built Levoria executable with its non-system Qt dependencies."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tarfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--qt", type=Path, required=True)
    parser.add_argument("--dependencies", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    source = Path(__file__).resolve().parents[1]
    destination = args.output.resolve()
    if destination.exists():
        raise SystemExit(f"Refusing to overwrite an existing bundle: {destination}")
    destination.mkdir(parents=True)
    (destination / "lib").mkdir()
    shutil.copy2(args.build / "levoria", destination / "levoria")
    shutil.copytree(args.build / "jars", destination / "jars")
    for group in ("platforms", "platformthemes", "imageformats", "iconengines", "tls", "wayland-decoration-client", "wayland-graphics-integration-client", "wayland-shell-integration"):
        if (args.qt / "plugins" / group).exists():
            shutil.copytree(args.qt / "plugins" / group, destination / "plugins" / group)
    (destination / "plugins/sqldrivers").mkdir(parents=True)
    shutil.copy2(args.qt / "plugins/sqldrivers/libqsqlite.so", destination / "plugins/sqldrivers/libqsqlite.so")
    env = dict(os.environ)
    env["LD_LIBRARY_PATH"] = f"{args.qt / 'lib'}:{args.dependencies / 'lib/x86_64-linux-gnu'}"
    queue = [destination / "levoria", *destination.glob("plugins/**/*.so")]
    copied = set()
    dependency_notices = {}
    dependency_paths = set()
    # Keep the host's C library and graphics driver dispatch. Other linked
    # libraries are included, including dependencies of dependencies.
    host_libraries = re.compile(r"^(?:libc\.so|libm\.so|libdl\.so|libpthread\.so|librt\.so|libresolv\.so|libnss_|ld-linux|libGL\.so|libEGL\.so|libGLX\.so|libGLdispatch\.so|libOpenGL\.so|libdrm|libgbm\.so)")
    while queue:
        executable = queue.pop()
        output = subprocess.check_output(["ldd", str(executable)], env=env, text=True)
        if "not found" in output:
            raise SystemExit(f"Unresolved dependencies for {executable}:\n{output}")
        for line in output.splitlines():
            match = re.search(r"(\S+) => (/\S+)", line)
            if not match:
                continue
            name, location = match.groups()
            path = Path(location)
            if host_libraries.match(name):
                continue
            if name in copied:
                continue
            copied.add(name)
            target = destination / "lib" / name
            shutil.copy2(path.resolve(), target)
            queue.append(target)
            # Preserve Debian copyright notices for the system libraries copied
            # into the bundle, including their transitive dependencies.
            dependency_paths.update((str(path), str(path.resolve())))
    if dependency_paths:
        owner = subprocess.run(["dpkg-query", "-S", *sorted(dependency_paths)], capture_output=True, text=True)
        for entry in owner.stdout.splitlines():
            package = entry.split(": ", 1)[0].split(":", 1)[0]
            notice = Path("/usr/share/doc") / package / "copyright"
            if notice.exists():
                dependency_notices[package] = notice
    (destination / "qt.conf").write_text("[Paths]\nPrefix=.\nPlugins=plugins\nLibraries=lib\n")
    entry = destination / "Levoria.sh"
    entry.write_text('''#!/bin/sh
set -eu
LEVORIA_BUNDLE_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
export LD_LIBRARY_PATH="$LEVORIA_BUNDLE_DIR/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$LEVORIA_BUNDLE_DIR/plugins"
export QT_QPA_PLATFORM_PLUGIN_PATH="$LEVORIA_BUNDLE_DIR/plugins/platforms"
exec "$LEVORIA_BUNDLE_DIR/levoria" "$@"
''')
    entry.chmod(0o755)
    for name in ("LICENSE", "COPYING.md", "README.md", "FEATURES.md", "VALIDATION.md", "RELEASING.md"):
        shutil.copy2(source / name, destination / name)
    licenses = destination / "licenses"
    licenses.mkdir()
    for package, notice in dependency_notices.items():
        shutil.copy2(notice, licenses / f"{package}-copyright")
    shutil.copy2(source / "libraries/libnbtplusplus/COPYING", licenses / "libnbtplusplus-COPYING")
    shutil.copy2(source / "libraries/libnbtplusplus/COPYING.LESSER", licenses / "libnbtplusplus-COPYING.LESSER")
    for root in (args.dependencies / "share/doc", Path("/usr/share/doc")):
        for package in ("qt6-base-dev", "libcmark-dev", "libqrencode-dev", "libtomlplusplus-dev", "libarchive-dev", "libgamemode0"):
            notice = root / package / "copyright"
            if notice.exists():
                shutil.copy2(notice, licenses / f"{package}-copyright")
    shutil.copytree(source / "program_info/levoria-licenses", licenses / "Qt", dirs_exist_ok=True)
    (destination / "BUILD-INFO.json").write_text(json.dumps({
        "name": "Levoria", "version": "2.0.0", "platform": "Linux x86_64",
        "minimum_tested_system": "Ubuntu 24.04", "qt": "6.8.3",
        "source": "Levoria 2.0 (accompanying project)",
        "status": "release candidate; see VALIDATION.md for tested scope and limits",
    }, indent=2) + "\n")
    archive = destination.parent / (destination.name + ".tar.gz")
    with tarfile.open(archive, "w:gz") as tar:
        tar.add(destination, arcname=destination.name)
    checksum = hashlib.sha256(archive.read_bytes()).hexdigest()
    archive.with_suffix(archive.suffix + ".sha256").write_text(f"{checksum}  {archive.name}\n")
    print(archive)


if __name__ == "__main__":
    main()
