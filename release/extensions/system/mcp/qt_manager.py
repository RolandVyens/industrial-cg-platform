# SPDX-FileCopyrightText: 2026 Blender Authors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Lazy entry points for the MCP configuration window."""

_window_cache = {"value": None}

__all__ = ('refresh_manager', 'shutdown_manager', 'show_manager')


def refresh_manager():
    window = _window_cache["value"]
    if window is not None:
        from blender_vfx_qt import qt_window_is_alive
        if qt_window_is_alive(window):
            window.refresh_from_blender()


def shutdown_manager():
    window = _window_cache["value"]
    _window_cache["value"] = None
    if window is not None:
        from blender_vfx_qt import qt_window_is_alive
        if qt_window_is_alive(window):
            window.shutdown()


def show_manager(action="", client=""):
    from blender_vfx_qt import ensure_runtime, show_unique_window

    bqt = ensure_runtime()
    from .qt_window import MCPWindow

    def factory():
        window = MCPWindow()

        def clear_cache():
            if _window_cache["value"] is window:
                _window_cache["value"] = None

        window.closing.connect(clear_cache)
        bqt.add(window, unique=True)
        return window

    window = show_unique_window(_window_cache, factory)
    window.refresh_from_blender()
    window.run_action(action or "status", client)
    return window
