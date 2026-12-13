# SPDX-FileCopyrightText: 2026 Blender Authors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""MCP settings backed by Blender preferences and an isolated CLI worker."""

import json

from PySide6 import QtCore, QtGui, QtWidgets

from . import integration
try:
    import icp_mcp_i18n as i18n
except ImportError:
    from . import i18n

_iface = i18n.pgettext_iface
_tip = i18n.pgettext_tip

__all__ = ('MCPWindow',)
# Lookup aliases are private implementation details.


_CLIENTS = {
    "claude": "Claude Desktop",
    "cursor": "Cursor",
    "vscode": "VS Code",
    "codex": "Codex",
}
_PRIMARY = "background:#355f94; color:#fff; border:1px solid #7fb1e8;"


def _set_text(widget, text):
    widget.setProperty("mcp_source_text", text)
    widget.setText(_iface(text))


def _label(text, color="#e6e6e6", bold=False):
    label = QtWidgets.QLabel()
    _set_text(label, text)
    label.setTextFormat(QtCore.Qt.TextFormat.PlainText)
    label.setStyleSheet(
        f"background:transparent; color:{color}; padding:0; font-weight:{600 if bold else 400};"
    )
    return label


def _button(text, slot, width=100):
    button = QtWidgets.QPushButton()
    _set_text(button, text)
    button.setAutoDefault(False)
    button.setMinimumSize(width, 28)
    button.clicked.connect(slot)
    return button


def _row(layout):
    row = QtWidgets.QHBoxLayout()
    row.setSpacing(8)
    layout.addLayout(row)
    return row


def _divider(layout):
    line = QtWidgets.QFrame()
    line.setFixedHeight(1)
    line.setStyleSheet("background:#292929; padding:0;")
    layout.addWidget(line)


class MCPWindow(QtWidgets.QDialog):
    def event(self, event):
        if event.type() == QtCore.QEvent.Type.WindowActivate and hasattr(self, '_fields'):
            self.refresh_from_blender()
        return super().event(event)

    closing = QtCore.Signal()

    def __init__(self):
        super().__init__()
        self.setObjectName("icp_blender_mcp_window")
        self.setWindowTitle("MCP")
        self.setMinimumWidth(560)
        self._process = None
        self._confirmation = None
        self._state = {}
        self._fields = {}
        self._clients = {}
        self._closing = False
        self._build_ui()
        self.refresh_from_blender()
        self.adjustSize()

    def _field(self, name, widget):
        self._fields[name] = widget
        widget.setObjectName(name)
        if isinstance(widget, QtWidgets.QCheckBox):
            widget.toggled.connect(lambda value: self._edit(name, value))
        else:
            widget.setStyleSheet("background:#292929;")
            widget.setMinimumHeight(26)
            if isinstance(widget, QtWidgets.QLineEdit):
                widget.editingFinished.connect(lambda: self._edit(name, widget.text().strip()))
            else:
                widget.setButtonSymbols(QtWidgets.QAbstractSpinBox.ButtonSymbols.NoButtons)
                widget.setKeyboardTracking(False)
                widget.valueChanged.connect(lambda value: self._edit(name, value))
        return widget

    def _build_ui(self):
        layout = QtWidgets.QVBoxLayout(self)
        layout.setContentsMargins(15, 13, 15, 13)
        layout.setSpacing(10)
        row = _row(layout)
        row.addWidget(_label("MCP", bold=True))
        row.addSpacing(6)
        self._dot = _label("\u25cf")
        row.addWidget(self._dot)
        self._bridge = _label("")
        self._bridge.setMinimumWidth(1)
        self._bridge.setTextInteractionFlags(QtCore.Qt.TextInteractionFlag.TextSelectableByMouse)
        row.addWidget(self._bridge, 1)
        self._toggle = _button("Start", self._toggle_bridge)
        row.addWidget(self._toggle)
        _divider(layout)
        row = _row(layout)
        row.addWidget(_label("Host"))
        row.addWidget(self._field("host", QtWidgets.QLineEdit()), 1)
        row.addWidget(_label("Port"))
        port = QtWidgets.QSpinBox()
        port.setRange(1024, 65535)
        port.setMinimumWidth(84)
        row.addWidget(self._field("port", port))
        row.addSpacing(15)
        row.addWidget(self._field("use_autostart", QtWidgets.QCheckBox(_iface("Auto Start"))))
        self._advanced = QtWidgets.QToolButton()
        _set_text(self._advanced, "Advanced")
        self._advanced.setCheckable(True)
        self._advanced.setToolButtonStyle(QtCore.Qt.ToolButtonStyle.ToolButtonTextBesideIcon)
        self._advanced.setArrowType(QtCore.Qt.ArrowType.RightArrow)
        self._advanced.setStyleSheet("background:transparent; font-weight:600; padding:0;")
        layout.addWidget(self._advanced, 0, QtCore.Qt.AlignmentFlag.AlignLeft)
        panel = QtWidgets.QWidget()
        grid = QtWidgets.QGridLayout(panel)
        grid.setContentsMargins(0, 0, 0, 0)
        settings = (
            ("Auto Start Delay", "autostart_delay", 0.0, 30.0, 0.1, 1),
            ("Timer Interval", "timer_interval_active", 0.05, 5.0, 0.01, 2),
            ("Idle Delay", "timer_interval_idle_delay", 1.0, 60.0, 1.0, 1),
            ("Timer Interval Idle", "timer_interval_idle", 0.1, 10.0, 0.1, 2),
        )
        for index, (title, name, low, high, step, digits) in enumerate(settings):
            spin = QtWidgets.QDoubleSpinBox()
            spin.setDecimals(digits)
            spin.setRange(low, high)
            spin.setSingleStep(step)
            spin.setSuffix(" s")
            line, col = divmod(index, 2)
            grid.addWidget(_label(title), line, col * 2)
            grid.addWidget(self._field(name, spin), line, col * 2 + 1)
        grid.addWidget(self._field("use_log", QtWidgets.QCheckBox(_iface("Log"))), 2, 0)
        panel.hide()
        layout.addWidget(panel)
        self._advanced.toggled.connect(panel.setVisible)
        self._advanced.toggled.connect(self._resize_advanced)
        _divider(layout)
        row = _row(layout)
        row.addWidget(_label("AI Clients", bold=True))
        row.addStretch()
        row.addWidget(_label("Configuration only", "#c4c4c4"))
        for client, name in _CLIENTS.items():
            frame = QtWidgets.QFrame()
            frame.setObjectName("Client")
            frame.setStyleSheet(
                "QFrame#Client {background:#20262e; border:1px solid #37414d; border-radius:6px; padding:0;}"
            )
            row = QtWidgets.QHBoxLayout(frame)
            row.setContentsMargins(12, 6, 6, 6)
            row.setSpacing(7)
            title = _label(name, "#f3f7fb", True)
            title.setMinimumWidth(126)
            row.addWidget(title)
            status = _label("Not checked", "#afbed0")
            status.setWordWrap(True)
            status.setMinimumWidth(130)
            row.addWidget(status, 1)
            install = _button("Add", lambda checked=False, key=client: self.run_action("install", key), 78)
            copy = _button("Copy Config", lambda checked=False, key=client: self.run_action("copy", key), 108)
            row.addWidget(install)
            row.addWidget(copy)
            self._clients[client] = (status, install, copy)
            layout.addWidget(frame)
        self._notice = _label("")
        self._notice.setWordWrap(True)
        self._notice.setTextInteractionFlags(QtCore.Qt.TextInteractionFlag.TextSelectableByMouse)
        self._notice.hide()
        layout.addWidget(self._notice)
        row = _row(layout)
        self._check = _button("Check Connection", lambda: self.run_action("check"), 148)
        row.addWidget(self._check)
        row.addWidget(_button("Help", self._help, 73))
        row.addStretch()
        row.addWidget(_button("Close", self.close))

    def _resize_advanced(self, expanded):
        arrow = QtCore.Qt.ArrowType
        self._advanced.setArrowType(arrow.DownArrow if expanded else arrow.RightArrow)
        self.resize(self.width(), self.sizeHint().height())

    def _message(self, text):
        self._notice_source = text
        self._notice.setText(i18n.translate_message(text))
        self._notice.setVisible(bool(text))
        self.resize(self.width(), self.sizeHint().height())

    def _help(self):
        self._message(
            "Start the bridge, add or update your AI client, then review its trust prompts and reload it. "
            "Copy Config allows manual setup. Check Connection tests the bundled server and Blender only."
        )

    def refresh_from_blender(self):
        if self._closing:
            return
        try:
            for widget in self.findChildren(QtWidgets.QWidget):
                source = widget.property("mcp_source_text")
                if source is not None:
                    widget.setText(_iface(source))
                tooltip = widget.property("mcp_source_tip")
                if tooltip is not None:
                    widget.setToolTip(i18n.translate_message(tooltip, _tip))
            self._fields["use_autostart"].setText(_iface("Auto Start"))
            self._fields["use_log"].setText(_iface("Log"))
            if hasattr(self, '_notice_source'):
                self._notice.setText(i18n.translate_message(self._notice_source))
            prefs = integration.preferences()
            for name, widget in self._fields.items():
                if name not in ('host', 'port'):
                    widget.setToolTip(_tip(prefs.bl_rna.properties[name].description))
            state = integration.snapshot()
            for name, widget in self._fields.items():
                with QtCore.QSignalBlocker(widget):
                    if isinstance(widget, QtWidgets.QCheckBox):
                        widget.setChecked(state[name])
                    elif isinstance(widget, QtWidgets.QLineEdit):
                        widget.setText(state[name])
                    else:
                        widget.setValue(state[name])
            previous = self._state
            self._state = state
            if previous and any(previous[k] != state[k] for k in ('host', 'port')):
                self._invalidate_clients()
                QtCore.QTimer.singleShot(0, lambda: self.run_action('status'))
            if previous and any(previous[k] != state[k] for k in ("running", "host", "port", "error")):
                self._message("")
            running = state["running"]
            text = _iface("Listening on {host}:{port}").format(host=state["host"], port=state["port"]) if running else _iface("Bridge stopped")
            self._bridge.setText(text)
            self._bridge.setToolTip(_tip("Listening on {host}:{port}").format(host=state["host"], port=state["port"]) if running else _tip("Bridge stopped"))
            self._dot.setStyleSheet("background:transparent; color:" + ("#8fc9a2" if running else "#bdbdbd"))
            _set_text(self._toggle, "Stop" if running else "Start")
            self._toggle.setStyleSheet("" if running else _PRIMARY)
            self._enable_controls()
            if state.get("error"):
                self._message(state["error"])
            elif not state["bundle_available"]:
                self._message("Bundled MCP server unavailable. Check your installation.")
        except Exception as exc:
            self._message(str(exc))

    def _enable_controls(self):
        idle = self._process is None and self._confirmation is None
        available = idle and self._state.get("bundle_available", False)
        editable = idle and not self._state.get("running")
        self._toggle.setEnabled(idle)
        for key in ("host", "port"):
            self._fields[key].setReadOnly(not editable)
            self._fields[key].setToolTip(
                "" if editable else _tip("Stop the bridge and finish any current operation to edit.")
            )
        self._check.setEnabled(available)
        for status, install, copy in self._clients.values():
            install.setEnabled(available and not status.property("unavailable"))
            copy.setEnabled(available)

    def _edit(self, name, value):
        if self._closing or value == self._state.get(name):
            return
        try:
            integration.set_preference(name, value)
        except Exception as exc:
            self.refresh_from_blender()
            self._message(str(exc))
            return
        self.refresh_from_blender()

    def _toggle_bridge(self):
        try:
            self._message("")
            if self._state["running"]:
                integration.stop_bridge()
            else:
                integration.start_bridge()
        except Exception as exc:
            self._message(str(exc))
        self.refresh_from_blender()

    def run_action(self, action, client="", confirm=False):
        if self._closing:
            return
        if self._process is not None or self._confirmation is not None:
            if action != "status":
                self._message("Finish the current operation before starting another.")
            return
        if not self._state.get("bundle_available"):
            return
        try:
            command = integration.worker_command(action, client, confirm=confirm)
            process = QtCore.QProcess(self)
            self._process = process
            self._action = action
            self._worker_address = (self._state['host'], self._state['port'])
            self._timed_out = False
            self._enable_controls()
            progress = {
                "status": "Reading client configuration\u2026",
                "copy": "Preparing configuration\u2026",
                "install": "Preparing client setup\u2026",
                "check": "Checking the bundled server and Blender bridge\u2026",
            }
            if action == "status":
                for status, install, _ in self._clients.values():
                    _set_text(status, "Not checked")
                    status.setToolTip("")
                    status.setProperty("unavailable", False)
                    _set_text(install, "Add")
            if action != "status" or not self._state.get("error"):
                self._message(progress[action])
            process.finished.connect(lambda code, result: self._finished(process, action, client, code, result))
            process.errorOccurred.connect(lambda error: self._process_error(process, error))
            timer = QtCore.QTimer(process)
            timer.setSingleShot(True)
            timer.timeout.connect(lambda: self._timeout(process))
            timer.start(30000 if action in ('check', 'install') else 15000)
            process.start(command[0], command[1:])
        except Exception as exc:
            if self._process is not None:
                self._release_process(self._process)
            self._message(str(exc))

    def _timeout(self, process):
        if process is not self._process:
            return
        self._timed_out = True
        process.kill()

    def _process_error(self, process, error):
        if process is self._process and error == QtCore.QProcess.ProcessError.FailedToStart:
            self._release_process(process)
            if self._closing:
                self.deleteLater()
                return
            self._message(f"Could not start the MCP worker. {process.errorString()}")

    def _release_process(self, process):
        self._process = None
        process.deleteLater()
        self._enable_controls()

    def _finished(self, process, action, client, code, result):
        if process is not self._process:
            return
        self._release_process(process)
        if self._closing:
            self.deleteLater()
            return
        if self._timed_out:
            self._invalidate_clients()
            self._message("Client setup stopped. Check configuration status; a completed update may remain."
                          if action == 'install' else "MCP worker timed out. Try again.")
            return
        if result == QtCore.QProcess.ExitStatus.CrashExit:
            self._message(f"MCP worker stopped unexpectedly (exit {code}).")
            return
        try:
            data = json.loads(bytes(process.readAllStandardOutput()))
            message = data.get("message", "")
            current = integration.snapshot()
            if (current['host'], current['port']) != self._worker_address:
                self.refresh_from_blender()
                self._invalidate_clients()
                QtCore.QTimer.singleShot(0, lambda: self.run_action('status'))
                return
            if action == "install" and data.get("confirmation_required") and client in _CLIENTS:
                token = data.get('confirmation_token')
                if not isinstance(token, str) or len(token) != 64:
                    raise ValueError('Missing configuration confirmation token')
                self._confirm(client, message, token)
                return
            if code or not data["ok"]:
                self._message(message or f"MCP worker failed (exit {code}).")
                return
            if action == "status":
                for key in _CLIENTS:
                    info = data["clients"][key]
                    self._client_status(key, info["status"], info.get("message", ""))
                self._message(self._state.get("error", ""))
                self._enable_controls()
                return
            if action == "copy":
                QtWidgets.QApplication.clipboard().setText(data["configuration"])
                message = f"Copied configuration for {_CLIENTS[client]}."
            elif action == "install":
                if data["status"] == "install_confirmation":
                    url = QtCore.QUrl(data["url"])
                    if (client != "cursor" or url.scheme() != "cursor" or
                            url.host() != "anysphere.cursor-deeplink" or url.path() != "/mcp/install" or
                            not QtGui.QDesktopServices.openUrl(url)):
                        self._message("Could not open Cursor setup. Use Copy Config instead.")
                        return
                    message = "Opened Cursor setup. Confirm installation in Cursor."
                else:
                    self._client_status(client, "configured", message)
                    message = message or f"Configured {_CLIENTS[client]}. Reload the client."
            self._message(message)
        except (ValueError, KeyError, TypeError, AttributeError) as exc:
            self._message(f"Invalid MCP worker response (exit {code}). {exc}")

    def _client_status(self, client, state, message):
        status, install, _ = self._clients[client]
        titles = {
            "configured": "Configured \u00b7 Reload client",
            "not_configured": "Not configured",
            "needs_update": "Update required",
            "error": "Read error",
        }
        _set_text(status, titles.get(state, "Unknown"))
        status.setProperty("mcp_source_tip", message)
        status.setToolTip(i18n.translate_message(message, _tip))
        status.setProperty("unavailable", state == "error")
        _set_text(install, "Update" if state in {"configured", "needs_update"} else "Add")

    def _invalidate_clients(self):
        for status, install, _copy in self._clients.values():
            _set_text(status, 'Not checked')
            status.setProperty('mcp_source_tip', '')
            status.setToolTip('')
            status.setProperty('unavailable', False)
            _set_text(install, 'Add')

    def _confirm(self, client, message, token):
        box = QtWidgets.QMessageBox(self)
        self._confirmation = box
        self._enable_controls()
        box.setWindowTitle(_iface("Update {client}?").format(client=_CLIENTS[client]))
        box.setTextFormat(QtCore.Qt.TextFormat.PlainText)
        box.setText(i18n.translate_message(message))
        buttons = QtWidgets.QMessageBox.StandardButton
        box.setStandardButtons(buttons.Yes | buttons.Cancel)
        box.button(buttons.Yes).setText(_iface("Yes"))
        box.button(buttons.Cancel).setText(_iface("Cancel"))
        box.setDefaultButton(buttons.Cancel)

        def answered(result):
            self._confirmation = None
            box.deleteLater()
            self._enable_controls()
            if self._closing:
                return
            if result == buttons.Yes:
                self.run_action("install", client, confirm=token)
            else:
                self._message("Update canceled. No configuration changed.")

        box.finished.connect(answered)
        box.open()

    def reject(self):
        # Escape must respect the same write-in-progress guard as the title-bar close button.
        self.close()

    def shutdown(self):
        self._closing = True
        if self._confirmation is not None:
            self._confirmation.reject()
        self.close()

    def closeEvent(self, event):
        self._closing = True
        self.closing.emit()
        self.setObjectName("")
        event.accept()
        # A stopped writer leaves either the original or a complete replacement.
        # Keep the parent alive until Qt delivers its final signal, and retain backups.
        if self._process is None:
            self.deleteLater()
        else:
            self._process.kill()
