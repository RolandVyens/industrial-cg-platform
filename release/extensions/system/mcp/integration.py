# SPDX-FileCopyrightText: 2026 Industrial CG Platform Contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Lightweight Blender-side adapter. MCP dependencies run in another Python."""
import json
import os
from pathlib import Path
import bpy

__all__ = ('preferences', 'snapshot', 'set_preference', 'start_bridge', 'stop_bridge', 'worker_command')

_PREFERENCE_NAMES = frozenset((
    'host', 'port', 'use_autostart', 'autostart_delay', 'timer_interval_active',
    'timer_interval_idle', 'timer_interval_idle_delay', 'use_log',
))


def preferences():
    return bpy.context.preferences.addons[__package__].preferences


def snapshot():
    from . import _State, mcp_to_blender_server
    prefs = preferences()
    root = Path(bpy.app.binary_path).resolve().parent
    return dict({name: getattr(prefs, name) for name in _PREFERENCE_NAMES},
                running=mcp_to_blender_server.is_running(), error=_State.autostart_error,
                bundle_available=(root / 'mcp/BUNDLE.json').is_file())


def set_preference(name, value):
    from . import cancel_pending_autostart, mcp_to_blender_server
    if name not in _PREFERENCE_NAMES:
        raise ValueError('Unknown MCP preference')
    if name in ('host', 'port') and mcp_to_blender_server.is_running():
        raise RuntimeError('Stop the bridge before changing its address')
    if name == 'host' and not str(value).strip():
        raise ValueError('Host must not be empty')
    prefs = preferences()
    if name == 'use_autostart' and not value:
        cancel_pending_autostart()
    if getattr(prefs, name) != value:
        setattr(prefs, name, value)
        bpy.context.preferences.is_dirty = True


def start_bridge():
    if 'FINISHED' not in bpy.ops.blmcp.server_start():
        raise RuntimeError('Could not start the MCP bridge; check Online Access and the port')


def stop_bridge():
    if 'FINISHED' not in bpy.ops.blmcp.server_stop():
        raise RuntimeError('Could not stop the MCP bridge')


def worker_command(action, client='', confirm=False):
    root = Path(bpy.app.binary_path).resolve().parent
    manifest_path = root / 'mcp/BUNDLE.json'
    if not manifest_path.is_file():
        raise RuntimeError('The bundled MCP Server is missing. Use the complete ICP release ZIP.')
    manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
    python = root / manifest.get('python_executable', manifest['family'] + '/python/bin/python.exe')
    launcher = root / 'mcp/launcher.py'
    if not python.is_file() or not launcher.is_file():
        raise RuntimeError('The bundled MCP Python or launcher is missing')
    prefs = preferences()
    command = [str(python), '-I', str(launcher), '--action', action,
               '--host', prefs.host, '--port', str(prefs.port), '--blender-pid', str(os.getpid())]
    if client:
        command.extend(['--client', client])
    if confirm:
        command.extend(['--confirm-token', confirm])
    return command
