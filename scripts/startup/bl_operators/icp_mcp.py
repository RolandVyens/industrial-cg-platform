# SPDX-FileCopyrightText: 2026 Industrial CG Platform Contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Always-discoverable native entrypoints for the optional bundled MCP bridge."""
import sys
import bpy
from bpy.props import EnumProperty
from bpy.types import Menu, Operator

_MODULE = 'bl_ext.system.mcp'
_CLIENTS = (('claude', 'Claude Desktop', ''), ('cursor', 'Cursor', ''),
            ('vscode', 'VS Code', ''), ('codex', 'Codex', ''))


def _bridge(enable=False):
    if _MODULE not in bpy.context.preferences.addons:
        if not enable:
            return None
        import addon_utils
        module = addon_utils.enable(_MODULE, default_set=True, persistent=True)
        if module is None:
            raise RuntimeError('The bundled MCP extension could not be enabled')
        # Configuration can load the optional extension without opening a socket.
        module.cancel_pending_autostart()
        bpy.context.preferences.is_dirty = True
        return module
    return sys.modules.get(_MODULE)


class WM_OT_icp_mcp(Operator):
    bl_idname = 'wm.icp_mcp'
    bl_label = 'MCP'
    bl_description = 'Configure ICP MCP or connect it to an AI client'

    action: EnumProperty(items=(
        ('CONFIGURE', 'Configure', ''), ('START', 'Start Bridge', ''),
        ('STOP', 'Stop Bridge', ''), ('INSTALL', 'Add to AI', ''),
        ('COPY', 'Copy Configuration', ''), ('CHECK', 'Check Connection', ''),
    ), default='CONFIGURE')
    client: EnumProperty(items=_CLIENTS)

    def execute(self, _context):
        try:
            module = _bridge(enable=True)
            if self.action == 'START':
                return bpy.ops.blmcp.server_start()
            if self.action == 'STOP':
                return bpy.ops.blmcp.server_stop()
            if bpy.app.background:
                raise RuntimeError('The MCP configuration window requires the Blender GUI')
            from importlib import import_module
            manager = import_module(module.__name__ + '.qt_manager')
            action = {'INSTALL': 'install', 'COPY': 'copy', 'CHECK': 'check'}.get(self.action, '')
            manager.show_manager(action, self.client if action in ('install', 'copy') else '')
        except Exception as ex:
            self.report({'ERROR'}, str(ex))
            return {'CANCELLED'}
        return {'FINISHED'}


def _client_items(layout, action):
    for identifier, label, _description in _CLIENTS:
        op = layout.operator('wm.icp_mcp', text=label)
        op.action = action
        op.client = identifier


class TOPBAR_MT_icp_mcp_add(Menu):
    bl_label = 'Add to AI'

    def draw(self, _context):
        _client_items(self.layout, 'INSTALL')


class TOPBAR_MT_icp_mcp_copy(Menu):
    bl_label = 'Copy Configuration'

    def draw(self, _context):
        _client_items(self.layout, 'COPY')


class TOPBAR_MT_icp_mcp(Menu):
    bl_label = 'MCP'

    def draw(self, _context):
        layout = self.layout
        module = _bridge()
        running = bool(module and module.mcp_to_blender_server.is_running())
        layout.label(text='Bridge listening' if running else 'Bridge stopped', icon='CHECKMARK' if running else 'PAUSE')
        layout.operator('wm.icp_mcp', text='Stop Bridge' if running else 'Start Bridge',
                        icon='PAUSE' if running else 'PLAY').action = 'STOP' if running else 'START'
        layout.operator('wm.icp_mcp', text='Configure...', icon='PREFERENCES').action = 'CONFIGURE'
        layout.separator()
        layout.menu('TOPBAR_MT_icp_mcp_add')
        layout.menu('TOPBAR_MT_icp_mcp_copy')
        layout.operator('wm.icp_mcp', text='Check Connection').action = 'CHECK'
        layout.separator()
        layout.operator('wm.url_open', text='MCP Help', icon='HELP').url = (
            'https://github.com/RolandVyens/industrial-cg-platform-mcp#mcp-server')


classes = (WM_OT_icp_mcp, TOPBAR_MT_icp_mcp_add, TOPBAR_MT_icp_mcp_copy, TOPBAR_MT_icp_mcp)
