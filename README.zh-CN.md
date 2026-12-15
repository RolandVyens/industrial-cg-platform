<!--
Keep this document short and link to the public documentation site for details.
See release/text/readme.html for packaged end-user notes.
-->

# Industrial CG Platform

<p align="center">
  <a href="https://cgweave.com/zh/feature-tracking">
    <img src="doc/readme/development-tracking-zh.svg" alt="开发追踪 — 开发进度、发布里程碑与路线图" width="384">
  </a>
</p>

<p align="center">
  <a href="README.md">English README</a>
  ·
  <a href="https://cgweave.com/zh/industrial-cg-platform/">中文官网</a>
  ·
  <a href="https://cgweave.com/en/industrial-cg-platform/">English</a>
  ·
  <a href="https://cgweave.com/fr/industrial-cg-platform/">Français</a>
  ·
  <a href="https://github.com/RolandVyens/industrial-cg-platform/releases">版本发布</a>
</p>

<p align="center">
  <a href="https://cgweave.com/zh/industrial-cg-platform/">
    <img width="180" alt="Industrial CG Platform Logo" src="https://cgweave.com/logo.webp">
  </a>
</p>

<p align="center">
  <strong>专为 VFX 打造。源于 Blender。为镜头而生。</strong><br>
  基于 Blender 的高级 VFX 工作流生产平台。
</p>

<p align="center">
  <a href="https://cgweave.com/zh/industrial-cg-platform/guide/getting-started">快速开始</a>
  ·
  <a href="https://cgweave.com/zh/industrial-cg-platform/features/deep-exr">功能</a>
  ·
  <a href="https://cgweave.com/zh/industrial-cg-platform/api/">API 参考</a>
  ·
  <a href="https://cgweave.com/zh/industrial-cg-platform/releases/">版本发布记录</a>
</p>

## 下载与启动

[5.3.1](https://github.com/RolandVyens/industrial-cg-platform/releases/tag/industrial-cg-platform-5.3.1-r4) 和 [5.2.5 LTS](https://github.com/RolandVyens/industrial-cg-platform/releases/tag/industrial-cg-platform-5.2.5-r4) 均提供 Windows 和 Linux 安装包。

- **Windows x64** — 解压 ZIP 后运行 `blender.exe`。
- **Linux x86_64（Beta）** — 需要 glibc 2.28 或更高版本。解压以 `-linux-x64-beta.tar.xz` 结尾的压缩包，在解压目录中运行 `./industrial-cg-platform`。如需注册桌面入口，请安装 `xdg-utils` 后运行 `./industrial-cg-platform --register`。

## 平台重点

- **环境雾（Environment Fog）** — 在世界着色器中使用 **Atmosphere Volume** 节点，模拟点光、聚光、面光和太阳光下的雾散射与吸收。支持 Density 和 Color 程序节点输入、灯组体积通道，以及 CPU 和 OptiX 下的 Alpha-only、Simple、Physical Deep EXR 输出。
- **灯光运动模糊** — 在快门时间内采样点光、聚光、面光和太阳光的变换动画，以及支持的灯光参数和着色器参数动画。沿用 Blender 现有的物体 Motion Blur 与 Steps 设置，Area Portal 不参与。
- **内置 MCP** — 可将 Claude Desktop、Cursor、VS Code Copilot 或 Codex 接入 Blender。两个平台均已包含 MCP 服务器（`icp-blender-mcp` 1.0.6）、依赖和桥接插件，无需另装 Python 或服务器。

顶部 **MCP** 菜单始终可见，桥接插件默认关闭。首次打开 **MCP > 配置…** 会启用插件，此时尚未开始监听。在 Blender 中允许在线访问后，点击 **启动** 即可监听 `localhost:9877`，再为所用客户端选择 **添加** 或 **复制配置**。如需以后也手动启动，请在保存偏好设置前关闭 **自动启动**。详见 [MCP 使用说明](doc/readme/mcp.md)。

<table>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/zh/industrial-cg-platform/features/deep-exr"><img src="doc/readme/features/deep-exr.webp" alt="Deep EXR 深度输出" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/zh/industrial-cg-platform/features/deep-exr">Deep EXR 深度输出</a></h3>
      <p>Cycles 原生 Deep EXR 输出，支持 CPU／OptiX，用于 Nuke 等工具中的深度合成。</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/zh/industrial-cg-platform/features/exr-overscan"><img src="doc/readme/features/overscan.webp" alt="EXR Overscan 溢画幅" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/zh/industrial-cg-platform/features/exr-overscan">EXR Overscan 溢画幅</a></h3>
      <p>Cycles 原生 EXR 溢画幅支持，在相机框外计算额外像素边缘，为镜头防抖、去畸变和图像变形提供缓冲。</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/zh/industrial-cg-platform/features/lightgroup-lobe-passes"><img src="doc/readme/features/lightgroups.webp" alt="灯光组分量通道" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/zh/industrial-cg-platform/features/lightgroup-lobe-passes">灯光组分量通道</a></h3>
      <p>逐灯光组的漫反射、光泽、透射、体积分量通道，支持直接光和间接光分离，实现精细重打光控制。</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/zh/industrial-cg-platform/features/shadow-color"><img src="doc/readme/features/shadow-color.webp" alt="阴影颜色" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/zh/industrial-cg-platform/features/shadow-color">阴影颜色</a></h3>
      <p>美术级逐灯光和逐世界阴影颜色控制，为阴影着色而不影响其余照明。</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/zh/industrial-cg-platform/features/viewlayer-manager"><img src="doc/readme/features/viewlayer.webp" alt="ViewLayer 管理器" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/zh/industrial-cg-platform/features/viewlayer-manager">ViewLayer 管理器</a></h3>
      <p>基于 Qt 的 ViewLayer 管理工具，提供预设系统、通道分组和批量 ViewLayer 操作。</p>
    </td>
  </tr>
</table>

## 文档入口

- [用户指南](https://cgweave.com/zh/industrial-cg-platform/guide/getting-started)
- [功能介绍](https://cgweave.com/zh/industrial-cg-platform/features/deep-exr)
- [API 参考手册](https://cgweave.com/zh/industrial-cg-platform/api/)
- [版本发布记录](https://cgweave.com/zh/industrial-cg-platform/releases/)
- [开发追踪](https://cgweave.com/zh/feature-tracking)
- [Industrial 3D 开源生态](https://cgweave.com/zh/)

## 仓库说明

本仓库保留 Blender 的完整上游历史。从源码构建 Industrial CG Platform 时，请先用 `GIT_LFS_SKIP_SMUDGE=1` 克隆，再按[源码获取说明](doc/readme/source-history.md)恢复 Blender 上游资源和指定版本的 PyPI 依赖包。

- [Blender Build Instructions](https://developer.blender.org/docs/handbook/building_blender/)
- [Blender Developer Documentation](https://developer.blender.org/docs/)

## 支持与赞助开发

Industrial CG Platform 是作为专注于生产的开源研发项目进行开发的。

- [在 Patreon 上支持](https://www.patreon.com/cw/RolandVyens)
- [在爱发电上支持](https://www.ifdian.net/a/mogubobi2)

## 许可

Released under the Blender License, GNU GPL v3 or later.
仓库中打包的第三方运行时组件保留各自的上游许可声明。

Copyright (C) 2026 RolandVyens
