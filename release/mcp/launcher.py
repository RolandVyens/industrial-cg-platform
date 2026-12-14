# SPDX-FileCopyrightText: 2026 Industrial CG Platform Contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Relocatable entrypoint. Invoke with the release's Python and -I."""
import json
import os
from pathlib import Path
import site
import sys

__all__ = ('DIRECTORY', 'ROOT', 'manifest')

DIRECTORY = Path(__file__).resolve().parent
manifest = json.loads((DIRECTORY / 'BUNDLE.json').read_text(encoding='utf-8'))
ROOT = DIRECTORY.parent
os.environ['BLENDER_PATH'] = str(ROOT / manifest.get('blender_executable', 'blender.exe' if os.name == 'nt' else 'blender'))
sys.dont_write_bytecode = True
# Only the explicitly shipped dependency directory, never the user's Python site.
site.addsitedir(str(DIRECTORY / 'packages'))
_dll_handles = []
for _directory in [DIRECTORY / 'packages/pywin32_system32', DIRECTORY / 'packages/win32']:
    if _directory.is_dir() and hasattr(os, 'add_dll_directory'):
        _dll_handles.append(os.add_dll_directory(str(_directory)))
sys.path.insert(0, str(DIRECTORY / 'packages'))

if '--action' in sys.argv:
    from blmcp.desktop import main
    raise SystemExit(main(DIRECTORY, manifest))

from blmcp import main
raise SystemExit(main())
