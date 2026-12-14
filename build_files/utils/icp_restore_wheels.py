# SPDX-License-Identifier: GPL-3.0-or-later
"""Restore the pinned ICP Qt wheels from PyPI, without GitHub LFS transfers."""

import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import urllib.request


def main():
    root = Path(__file__).resolve().parents[2]
    manifest = json.loads(Path(__file__).with_name('icp_wheels.linux.json' if sys.platform.startswith('linux') else 'icp_wheels.json').read_text(encoding='utf-8'))
    for row in manifest['wheels']:
        path, oid, size = row['path'], row['sha256'], row['bytes']
        assert path.startswith('release/extensions/system/blender_vfx_qt_runtime/wheels/')
        assert '..' not in Path(path).parts and row['url'].startswith('https://files.pythonhosted.org/')
        expected = f'version https://git-lfs.github.com/spec/v1\noid sha256:{oid}\nsize {size}\n'.encode()
        committed = subprocess.check_output(['git', '-C', str(root), 'show', 'HEAD:' + path])
        if committed != expected:
            raise RuntimeError('Checkout does not match the pinned wheel manifest: ' + path)
        if (root/path).is_file() and hashlib.sha256((root/path).read_bytes()).hexdigest() == oid:
            print('Verified existing', Path(path).name, flush=True)
            continue
        print('Downloading and checking', Path(path).name, flush=True)
        with tempfile.TemporaryFile() as temp:
            digest = hashlib.sha256()
            count = 0
            with urllib.request.urlopen(row['url'], timeout=120) as response:
                while chunk := response.read(1024 * 1024):
                    count += len(chunk)
                    if count > size:
                        raise RuntimeError('Download exceeds pinned length: ' + path)
                    digest.update(chunk)
                    temp.write(chunk)
            if count != size or digest.hexdigest() != oid:
                raise RuntimeError('Download hash or length mismatch: ' + path)
            temp.seek(0)
            # Older LFS versions use the current pointer file's size as a filename hint.
            # The verified download is the input here, so omit that unrelated hint.
            cleaned = subprocess.run(['git', '-C', str(root), 'lfs', 'clean'],
                                     stdin=temp, stdout=subprocess.PIPE, check=True).stdout
            if cleaned != expected:
                raise RuntimeError('Git LFS produced an unexpected pointer: ' + path)
        # Native LFS checkout preserves existing modified working files.
        subprocess.run(['git', '-C', str(root), 'lfs', 'checkout', '--', path], check=True)
        with (root / path).open('rb') as restored:
            if hashlib.file_digest(restored, 'sha256').hexdigest() != oid:
                raise RuntimeError('Working file was not restored; check local modifications: ' + path)
    print('All', len(manifest['wheels']), 'PyPI wheels restored and verified. No GitHub LFS upload or download was used.')


if __name__ == '__main__':
    main()
