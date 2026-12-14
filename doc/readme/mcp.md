# ICP Blender MCP / ICP Blender MCP 使用说明

Integrated Windows/Linux 5.2.5 LTS and 5.3.1 packages include the complete Server and pinned dependencies alongside the optional bridge. Use the top **MCP > Configure...** menu, **Start**, then **Add** for Claude Desktop, Cursor, local VS Code Copilot or Codex. No separate Python or pip installation is required. Source and GPL notices: [industrial-cg-platform-mcp](https://github.com/RolandVyens/industrial-cg-platform-mcp).

Windows/Linux 集成包已包含 Server、依赖和桥接。顶部 MCP 原生菜单打开 Qt 配置窗口，点击 Start 及对应 AI 的 Add/Update 即可接入。地址、端口、Auto Start 与插件偏好设置共用；运行时先停止再改地址。窗口关闭不停止桥接，使用 Stop 停止。高级项保留延迟、轮询与日志。

Add/Update preserves other MCP entries and tool approvals and backs up changed files. Conflicting ICP entries require confirmation. Cursor opens its native install prompt; VS Code targets local Copilot user configuration. Unknown/commented JSON is preserved; use Copy Config for manual setup. Codex TOML comments are retained. Configured means the entry was read back, not that an AI session connected. Reload the client and accept its own trust prompts. Check Connection checks only the bundled Server and this Blender bridge. Moving the Blender folder requires Update to refresh client paths. Online Access remains Blender's native permission.

只修改 ICP 条目并保留原文件备份；配置成功与连接成功分别显示。移动 Blender 文件夹后需点 Update。远程/WSL/容器端另行配置。本包 Server 身份为 icp-blender-mcp 1.0.6，提供 28 工具。以下独立安装方式适用于自行安装 Server 的其他环境。

## Optional standalone install / 可选独立安装

Use a separate Python 3.10+ environment, because the upstream server also uses the `blmcp` module name. In PowerShell, from a directory of your choice:

使用独立的 Python 3.10+ 环境，避免与其他 Blender MCP 共用同名模块。在自行选择的目录中执行：

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install "git+https://github.com/RolandVyens/industrial-cg-platform-mcp.git@78be10015af32fbe63e221a2f9bebca6b444aa4a#subdirectory=mcp"
```

Enable **Edit > Preferences > Add-ons > MCP (Industrial CG Platform)** in Blender. For interactive tools, start the bridge in its preferences. Default address: `localhost:9877`. Auto Start needs Blender's **Allow Online Access** permission; offline mode leaves the bridge stopped and Blender remains usable. Background `_for_cli` tools use `BLENDER_PATH` and do not require a running bridge.

在 **编辑 > 偏好设置 > 插件** 启用 **MCP (Industrial CG Platform)**。交互工具还需在插件偏好设置中启动桥接，默认地址 `localhost:9877`。自动启动需要 Blender 的 **Allow Online Access** 权限；离线模式下桥接保持停止，Blender 仍可正常使用。后台 `_for_cli` 工具通过 `BLENDER_PATH` 启动 Blender，无需运行桥接。

## MCP client / 客户端配置

Replace both example paths with your actual paths. / 将示例中的两处路径换为实际路径。

```json
{
  "mcpServers": {
    "icp-blender-mcp": {
      "command": "C:/path/to/.venv/Scripts/icp-blender-mcp.exe",
      "env": {"BLENDER_PATH": "C:/path/to/industrial-cg-platform/blender.exe"}
    }
  }
}
```

After reconnecting, check that server initialization identifies **icp-blender-mcp 1.0.6**, then call `get_icp_environment_info` (interactive) or `get_icp_environment_info_for_cli` with a saved `.blend` path. These tools report the actual Blender build and ICP capabilities. Multiple bridges need different ports; set `BLENDER_MCP_HOST` / `BLENDER_MCP_PORT` to match their preferences.

重连后确认服务器身份为 **icp-blender-mcp 1.0.6**。交互连接调用 `get_icp_environment_info`；后台调用 `get_icp_environment_info_for_cli` 并提供已保存的 `.blend` 路径，可核对实际构建和 ICP 能力。多套桥接需使用不同端口，并让客户端 `BLENDER_MCP_HOST` / `BLENDER_MCP_PORT` 与插件一致。

Background tools read the named file from disk only when the initial bridge connection is explicitly refused. A matching open file with unsaved edits uses a temporary snapshot; timeout, malformed response or save failure stops the request. This follows Blender's `bpy.data.is_dirty`: Python edits can leave that flag unset. Save a copy or inspect the live scene directly when that distinction matters. Synchronous background execution has a 120-second limit; late snapshot completion after timeout is not managed as an asynchronous job.

后台工具仅在初次桥接连接明确被拒绝时读取磁盘文件；同名已打开工程有未保存修改时使用临时快照。超时、响应错误或保存失败会终止请求。判断沿用 Blender 的 `bpy.data.is_dirty`，Python 修改可能不设置该标志；需要时先保存副本或直接查看交互场景。同步后台执行上限 120 秒，超时后才完成的快照不作为异步任务管理。

Integrated Linux packages use the bundled `5.x/python/bin/python3.13`, the root `mcp/launcher.py`, and Linux-specific dependency wheels. The MCP menu and configuration window share the existing X11 Qt runtime. Client paths follow Linux configuration locations; actual application sessions require their own reload and trust prompts.

Linux GUI: run `./industrial-cg-platform` from the extracted package. To register the application menu entry, optionally run `./industrial-cg-platform --register`; this uses Blender's normal desktop/file association registration and binds the entry to this installation. The packaged `.desktop` file is its registration template.

Linux desktop registration requires system `xdg-utils`. The included `.desktop` is a registration template; `./industrial-cg-platform --register` binds the application menu to this installation.
