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
  基于 Blender 的高级 VFX 工作流生产分支。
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

## 关于本分支

Blender 已经是一个非常强大的创作工具，但 VFX 生产通常需要的不只是视口里的漂亮结果。一个真正的镜头制作流程需要能够无缝导入合成软件的渲染数据，需要能够在每个镜头中保持可控的灯光调整能力，还需要对艺术家、技术总监（TD）和渲染农场都有意义的输出行为。

**Industrial CG Platform** 是一个源自 Blender 的生产级 VFX 分支，专为 VFX 工作室、灯光师、合成师、技术总监（TD）、流程开发者和小型团队打造——推动 Blender 向真实影视特效流程走得更远，同时保持与上游 Blender 足够近的距离，以确保长期可维护性。

**Windows x64** 与 **Linux x86_64（Beta）** 预编译包可在 [GitHub Releases](https://github.com/RolandVyens/industrial-cg-platform/releases) 获取，完整文档、工作流指南与更新记录维护在 [CGWeave 文档站点](https://cgweave.com/zh/industrial-cg-platform/)。

## 分支重点

<table>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/zh/industrial-cg-platform/features/deep-exr"><img src="doc/readme/features/deep-exr.webp" alt="Deep EXR 深度输出" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/zh/industrial-cg-platform/features/deep-exr">Deep EXR 深度输出</a></h3>
      <p>Cycles 原生 Deep EXR 输出，支持 CPU 与 OptiX，将颜色或不透明度与深度区间一起输出，用于 Nuke 等工具的深度合成。</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/zh/industrial-cg-platform/features/atmosphere-volume"><img src="doc/readme/features/atmosphere-volume.webp" alt="实时大气灯光雾" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/zh/industrial-cg-platform/features/atmosphere-volume">实时大气灯光雾</a></h3>
      <p>通过世界着色器的 Atmosphere Volume 节点实现快速大气散射与体积光束，支持点光、聚光、面光与太阳光，原生兼容程序化 Density/Color、灯光组体积通道与 Deep EXR 输出。</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/zh/industrial-cg-platform/features/exr-overscan"><img src="doc/readme/features/overscan.webp" alt="EXR Overscan 溢画幅" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/zh/industrial-cg-platform/features/exr-overscan">EXR Overscan 溢画幅</a></h3>
      <p>Cycles 原生 EXR 溢画幅支持，在相机画幅外渲染额外像素边缘，为镜头去畸变、防抖和图像变形留出安全边。</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/zh/industrial-cg-platform/features/light-motion-blur"><img src="doc/readme/features/light-motion-blur.webp" alt="灯光运动模糊" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/zh/industrial-cg-platform/features/light-motion-blur">灯光运动模糊</a></h3>
      <p>为动画点光、聚光、面光与太阳光提供快门时间运动模糊采样，沿用 Blender 原生 Motion Blur 与 Steps 控制，兼容 Light Tree 与 Constant 快门。</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/zh/industrial-cg-platform/features/shadow-color"><img src="doc/readme/features/shadow-color.webp" alt="阴影颜色" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/zh/industrial-cg-platform/features/shadow-color">阴影颜色</a></h3>
      <p>美术级逐灯光与逐世界阴影染色控制，独立调整阴影色彩而不影响其余照明。</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/zh/industrial-cg-platform/features/lightgroup-lobe-passes"><img src="doc/readme/features/lightgroups.webp" alt="灯光组分量通道" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/zh/industrial-cg-platform/features/lightgroup-lobe-passes">灯光组分量通道</a></h3>
      <p>按灯光组拆分的漫反射、光泽、透射与体积分量通道，支持直接光与间接光分离，便于后期精细重打光。</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/zh/industrial-cg-platform/features/viewlayer-manager"><img src="doc/readme/features/viewlayer.webp" alt="ViewLayer 管理器" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/zh/industrial-cg-platform/features/viewlayer-manager">ViewLayer 管理器</a></h3>
      <p>基于 Qt 的独立多 ViewLayer 管理窗口，集中管理渲染通道、通道分组、预设与批量 ViewLayer 操作。</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/zh/industrial-cg-platform/features/mcp-server"><img src="doc/readme/features/mcp-server.webp" alt="内置 MCP 服务" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/zh/industrial-cg-platform/features/mcp-server">内置 MCP 服务</a></h3>
      <p>内置完整的 MCP 服务器与桥接插件，开箱接入 Claude Desktop、Cursor、VS Code Copilot 或 Codex，无需单独安装 Python；从顶部菜单 <strong>MCP &gt; 配置…</strong> 即可启用。<a href="doc/readme/mcp.md">使用说明 →</a></p>
    </td>
  </tr>
</table>

## 快速开始

- **Windows x64** — 从 [Releases](https://github.com/RolandVyens/industrial-cg-platform/releases) 下载 ZIP 解压后直接运行 `blender.exe`。
- **Linux x86_64（Beta）** — 需 Rocky Linux 8 及以上（glibc 2.28+）。解压 `.tar.xz` 后运行 `./industrial-cg-platform`（可选执行 `./industrial-cg-platform --register` 注册桌面入口，需安装 `xdg-utils`）。
- **AI / MCP 接入** — 从顶部菜单打开 **MCP > 配置…** 启动本地桥接（`localhost:9877`）并配置客户端，详见 [MCP 使用说明](doc/readme/mcp.md)。

## 文档入口

- [用户指南](https://cgweave.com/zh/industrial-cg-platform/guide/getting-started)
- [功能介绍](https://cgweave.com/zh/industrial-cg-platform/features/deep-exr)
- [API 参考手册](https://cgweave.com/zh/industrial-cg-platform/api/)
- [版本发布记录](https://cgweave.com/zh/industrial-cg-platform/releases/)
- [开发追踪](https://cgweave.com/zh/feature-tracking)
- [Industrial 3D 开源生态](https://cgweave.com/zh/)

## 从源码构建

本仓库保留 Blender 的完整上游 Git 历史。从源码构建时，请先用 `GIT_LFS_SKIP_SMUDGE=1` 克隆，再按[源码获取说明](doc/readme/source-history.md)恢复 Blender 上游资源与指定版本的 PyPI 依赖包。

- [Blender Build Instructions](https://developer.blender.org/docs/handbook/building_blender/)
- [Blender Developer Documentation](https://developer.blender.org/docs/)

## 支持与赞助开发

Industrial CG Platform 是作为专注于生产的开源研发项目进行开发的。如果本分支对你的工作室、制作流程或个人创作有所帮助，你的赞助将直接支持那些很难以“小插件”形式实现的底层功能研发——包括渲染输出行为、深度数据、Qt 运行时整合以及面向流程的文档。

- [在 Patreon 上支持](https://www.patreon.com/cw/RolandVyens)
- [在爱发电上支持](https://www.ifdian.net/a/mogubobi2)

## 许可

Released under the Blender License, GNU GPL v3 or later.
仓库中打包的第三方运行时组件保留各自的上游许可声明。

Copyright (C) 2026 RolandVyens
