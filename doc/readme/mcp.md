# ICP Blender MCP Setup Guide

[简体中文说明](#icp-blender-mcp-使用说明) · [MCP Server Repository](https://github.com/RolandVyens/industrial-cg-platform-mcp)

Integrated Windows and Linux packages include the complete MCP server (`icp-blender-mcp` 1.0.6, 28 tools), its pinned Python dependencies, and the Blender bridge add-on. No separate Python or `pip` installation is required.

## Quick Setup (Bundled Package)

1. Open **MCP > Configure...** from the top menu bar. The menu is always available; the bridge add-on is disabled by default, and opening this window enables the add-on without starting a listening socket.
2. Ensure **Allow Online Access** is enabled in Blender Preferences, then click **Start** to listen on `localhost:9877`.
3. Click **Add** (or **Update**) for Claude Desktop, Cursor, local VS Code Copilot, or Codex. Use **Copy Config** for manual setup.
4. Reload your client and accept its trust prompts. To verify from the client, call `get_icp_environment_info` and confirm the reported build and branch capabilities.

### Bridge & Configuration Behavior

- **Settings & Lifecycle** — Host, port, **Auto Start**, startup delay, polling, and logging are shared with **Edit > Preferences > Add-ons > MCP (Industrial CG Platform)**. Stop the bridge before changing its address. Closing the Qt configuration window leaves the bridge running; use **Stop** to shut it down. To keep startup manual on future launches, turn off **Auto Start** before saving preferences.
- **Safe Client Updates** — **Add** / **Update** modifies only the ICP entry, preserves other MCP servers and tool approvals, creates backups of edited files, and asks before replacing a conflicting ICP entry. Cursor opens its native install prompt; VS Code targets local Copilot user settings (configure remote, WSL, or container sessions separately). Unknown/commented JSON is left untouched (use **Copy Config**); Codex TOML comments are preserved.
- **Status & Folder Moves** — *Configured* confirms the entry was written and read back, not that an AI session has connected. **Check Connection** tests only the bundled server and this Blender bridge. If you move the Blender folder, run **Update** to refresh client paths.
- **Linux Notes** — Linux packages use the bundled `5.x/python/bin/python3.13`, `mcp/launcher.py`, and Linux wheels, sharing the existing X11 Qt runtime. Launch the GUI with `./industrial-cg-platform` from the extracted folder. To optionally register a desktop application entry bound to this installation, install `xdg-utils` and run `./industrial-cg-platform --register` (using the packaged `.desktop` template).

## Background CLI Tools (`*_for_cli`)

Background tools launch Blender via `BLENDER_PATH` and do not require a running bridge:

- Disk files are read only when the initial bridge connection is explicitly refused.
- A matching open file with unsaved edits uses a temporary snapshot; timeouts, malformed responses, or save failures stop the request.
- Dirty detection follows Blender's `bpy.data.is_dirty` (Python edits can leave this flag unset — save a copy or inspect the live scene directly when that matters).
- Synchronous background runs have a 120-second timeout; late snapshot completion after timeout is not tracked as an async job.

## Optional Standalone Server Install

For custom environments outside the integrated package, install into a dedicated Python 3.10+ virtual environment (upstream Blender MCP also uses the `blmcp` module name):

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install "git+https://github.com/RolandVyens/industrial-cg-platform-mcp.git@78be10015af32fbe63e221a2f9bebca6b444aa4a#subdirectory=mcp"
```

Enable **Edit > Preferences > Add-ons > MCP (Industrial CG Platform)** in Blender and start the bridge (`localhost:9877`). Then add a client entry with your actual paths:

```json
{
  "mcpServers": {
    "icp-blender-mcp": {
      "command": "C:/path/to/.venv/Scripts/icp-blender-mcp.exe",
      "env": {
        "BLENDER_PATH": "C:/path/to/industrial-cg-platform/blender.exe"
      }
    }
  }
}
```

After reconnecting, verify server initialization reports **`icp-blender-mcp` 1.0.6**, then call `get_icp_environment_info` (interactive) or `get_icp_environment_info_for_cli` with a saved `.blend` path. Multiple concurrent bridges require distinct ports; match `BLENDER_MCP_HOST` and `BLENDER_MCP_PORT` to the bridge preferences.

---

# ICP Blender MCP 使用说明

[English Guide](#icp-blender-mcp-setup-guide) · [MCP 源码仓库](https://github.com/RolandVyens/industrial-cg-platform-mcp)

Windows 与 Linux 集成包已内置完整的 MCP 服务器（`icp-blender-mcp` 1.0.6，共 28 个工具）、全部依赖以及 Blender 桥接插件，无需单独安装 Python 或使用 `pip`。

## 快速接入（集成包）

1. 在顶部菜单栏打开 **MCP > 配置…**。菜单始终可见，桥接插件默认关闭；首次打开配置窗口会自动启用插件，但尚未开始监听端口。
2. 确保已在 Blender 偏好设置中启用 **Allow Online Access（允许在线访问）**，点击 **启动（Start）** 开始监听 `localhost:9877`。
3. 为 Claude Desktop、Cursor、本地 VS Code Copilot 或 Codex 点击 **添加（Add）** 或 **更新（Update）**；如需手动配置，可使用 **复制配置（Copy Config）**。
4. 重新加载客户端并确认信任提示。连接后可在客户端调用 `get_icp_environment_info` 核对当前构建与分支能力。

### 桥接与配置说明

- **设置与生命周期** — 地址、端口、**自动启动（Auto Start）**、延迟、轮询与日志设置均与 **编辑 > 偏好设置 > 插件 > MCP (Industrial CG Platform)** 共用。修改地址或端口前请先停止桥接。关闭配置窗口不会停止运行中的桥接，需要通过 **停止（Stop）** 关闭。若希望以后启动 Blender 时保持手动开启，请在保存偏好设置前关闭 **自动启动**。
- **安全的客户端写入** — **添加 / 更新** 仅修改 ICP 条目，保留其余 MCP 配置与工具授权并自动备份原文件，遇到冲突条目会先弹窗确认。Cursor 会调用原生安装弹窗；VS Code 仅写入本地 Copilot 用户配置（远程 / WSL / 容器端需单独配置）。遇到含注释或非常规 JSON 时会保持原文件不动，可改用 **复制配置**；Codex 的 TOML 注释会被保留。
- **状态识别与目录移动** — “已配置”仅表示配置已写回校验，不代表 AI 会话已建立连接；**检查连接（Check Connection）** 仅测试内置服务器与当前 Blender 桥接。移动 Blender 安装目录后，请点击 **更新（Update）** 刷新客户端路径。
- **Linux 说明** — Linux 集成包使用随包的 `5.x/python/bin/python3.13`、`mcp/launcher.py` 和 Linux 依赖 wheel，复用现有 X11 Qt 运行时。在解压目录运行 `./industrial-cg-platform` 启动界面；如需注册绑定到当前目录的桌面应用菜单，请先安装 `xdg-utils` 后执行 `./industrial-cg-platform --register`（使用包内 `.desktop` 模板）。

## 后台 CLI 工具（`*_for_cli`）

后台工具通过 `BLENDER_PATH` 启动无界面 Blender，不依赖运行中的桥接：

- 仅当首次连接桥接被明确拒绝时，才直接从磁盘读取目标 `.blend` 文件。
- 若同名工程已在 Blender 中打开且存在未保存改动，会生成临时快照供读取；超时、响应异常或保存失败会中止本次请求。
- 脏状态判断沿用 Blender 的 `bpy.data.is_dirty`（部分 Python 修改可能不置位该标志；如在意该差异，请先另存副本或直接检查实时场景）。
- 同步后台执行上限为 120 秒，超时后才完成的快照不作为异步任务管理。

## 可选独立安装

如需在集成包之外的自定义环境独立部署服务器，请使用单独的 Python 3.10+ 虚拟环境（避免与其他使用 `blmcp` 模块名的 Blender MCP 冲突）：

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install "git+https://github.com/RolandVyens/industrial-cg-platform-mcp.git@78be10015af32fbe63e221a2f9bebca6b444aa4a#subdirectory=mcp"
```

在 Blender 的 **编辑 > 偏好设置 > 插件** 中启用 **MCP (Industrial CG Platform)** 并启动桥接（默认 `localhost:9877`），然后在客户端填入实际路径：

```json
{
  "mcpServers": {
    "icp-blender-mcp": {
      "command": "C:/path/to/.venv/Scripts/icp-blender-mcp.exe",
      "env": {
        "BLENDER_PATH": "C:/path/to/industrial-cg-platform/blender.exe"
      }
    }
  }
}
```

重连后确认服务器标识为 **`icp-blender-mcp` 1.0.6**，再调用 `get_icp_environment_info`（交互）或 `get_icp_environment_info_for_cli`（后台，附已保存的 `.blend` 路径）。多套桥接需使用不同端口，并将客户端的 `BLENDER_MCP_HOST` / `BLENDER_MCP_PORT` 与插件偏好设置保持一致。
