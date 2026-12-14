# SPDX-FileCopyrightText: 2026 Industrial CG Platform Contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Assemble an isolated MCP payload; never install into Blender site-packages."""
import argparse
import hashlib
import importlib.metadata
import json
from pathlib import Path
import shutil
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--uv', default='uv')
    parser.add_argument('--python', default=sys.executable)
    args = parser.parse_args()
    if not __debug__:
        raise RuntimeError('MCP bundling requires Python without optimization')
    source = Path(__file__).resolve().parents[2]
    inputs = source / 'release/mcp'
    args.output.mkdir(parents=True, exist_ok=False)
    info = json.loads((inputs / 'SERVER.json').read_text(encoding='utf-8'))
    wheel = inputs / 'wheels' / info['wheel']
    lock_name = 'requirements-linux.lock' if sys.platform.startswith('linux') else 'requirements.lock'
    assert hashlib.sha256(wheel.read_bytes()).hexdigest() == info['wheel_sha256'], 'MCP source wheel changed'
    shutil.copy2(inputs / 'launcher.py', args.output / 'launcher.py')
    subprocess.run([args.uv, 'pip', 'install', '--python', args.python, '--target', str(args.output/'packages'),
                    '--requirements', str(inputs/lock_name), str(wheel)], check=True)
    files = {str(p.relative_to(args.output)).replace('\\','/'): hashlib.sha256(p.read_bytes()).hexdigest()
             for p in args.output.rglob('*') if p.is_file() and p.suffix != '.pyc'}
    versions = {d.metadata['Name']: d.version for d in importlib.metadata.distributions(path=[str(args.output/'packages')])}
    # Family is derived from this source, not from a developer's installed Blender.
    header = (source/'source/blender/blenkernel/BKE_blender_version.h').read_text()
    import re
    version = int(re.search(r'#define BLENDER_VERSION\s+(\d+)', header)[1])
    manifest = dict(family=str(version//100)+'.'+str(version%100), server_version=info['server_version'],
                    wheel_sha256=info['wheel_sha256'], distributions=versions, files=files,
                    source_sha=subprocess.check_output(['git', '-C', str(source), 'rev-parse', 'HEAD'], text=True).strip(),
                    inputs_sha256={name: hashlib.sha256((inputs/name).read_bytes()).hexdigest()
                                   for name in ('SERVER.json', lock_name, 'launcher.py', 'wheels/'+info['wheel'])})
    manifest.update(platform=sys.platform, requirements_file=lock_name,
                    blender_executable='blender.exe' if sys.platform == 'win32' else 'blender',
                    python_executable=manifest['family']+'/python/bin/'+('python.exe' if sys.platform == 'win32' else 'python'+'.'.join(map(str,sys.version_info[:2]))))
    (args.output/'BUNDLE.json').write_text(json.dumps(manifest,indent=2)+'\n', encoding='utf-8')
    print(json.dumps(dict(output=str(args.output.resolve()),files=len(files),distributions=len(versions))))


if __name__ == '__main__':
    main()
