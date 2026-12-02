#!/usr/bin/env python3
"""Archive corresponding Levoria source, excluding builds and local user data."""
import argparse
import hashlib
from pathlib import Path
import tarfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
source = Path(__file__).resolve().parents[1]
if a.output.exists():
    raise SystemExit(f'Refusing to overwrite {a.output}')
directories = {'.github', 'buildconfig', 'cmake', 'launcher', 'libraries', 'nix', 'packaging', 'program_info', 'scripts', 'tests'}
excluded = {'.git', '__pycache__', '.DS_Store'}
a.output.parent.mkdir(parents=True, exist_ok=True)
with tarfile.open(a.output, 'w:gz') as archive:
    for path in sorted(source.iterdir()):
        if path.is_file() and (path.suffix in {'.md', '.txt', '.json', '.nix', '.lock'} or path.name in {'LICENSE', 'Containerfile', '.gitmodules', '.gitattributes', '.gitignore', '.clang-format', '.clang-tidy', '.editorconfig'}):
            archive.add(path, arcname=f'Levoria-2.0.0-source/{path.name}', recursive=False)
        elif path.name in directories:
            for child in sorted(path.rglob('*')):
                relative = child.relative_to(source)
                if any(part in excluded for part in relative.parts) or child.is_symlink():
                    continue
                archive.add(child, arcname=f'Levoria-2.0.0-source/{relative}', recursive=False)
a.output.with_suffix(a.output.suffix + '.sha256').write_text(f'{hashlib.sha256(a.output.read_bytes()).hexdigest()}  {a.output.name}\n')
print(a.output.resolve())
