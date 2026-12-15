<!--
Keep this document short and link to the public documentation site for details.
See release/text/readme.html for packaged end-user notes.
-->

# Industrial CG Platform

<p align="center">
  <a href="https://cgweave.com/en/feature-tracking">
    <img src="doc/readme/development-tracking-en.svg" alt="Development Tracking — progress, releases, and roadmap" width="384">
  </a>
</p>

<p align="center">
  <a href="https://cgweave.com/en/industrial-cg-platform/">Website</a>
  ·
  <a href="README.zh-CN.md">简体中文</a>
  ·
  <a href="https://cgweave.com/zh/industrial-cg-platform/">中文官网</a>
  ·
  <a href="https://cgweave.com/fr/industrial-cg-platform/">Français</a>
  ·
  <a href="https://github.com/RolandVyens/industrial-cg-platform/releases">Releases</a>
</p>

<p align="center">
  <a href="https://cgweave.com/en/industrial-cg-platform/">
    <img width="180" alt="Industrial CG Platform Logo" src="https://cgweave.com/logo.webp">
  </a>
</p>

<p align="center">
  <strong>Built for VFX. Built from Blender. Built for shots.</strong><br>
  A Blender-based production branch for advanced VFX workflows.
</p>

<p align="center">
  <a href="https://cgweave.com/en/industrial-cg-platform/guide/getting-started">Getting Started</a>
  ·
  <a href="https://cgweave.com/en/industrial-cg-platform/features/deep-exr">Features</a>
  ·
  <a href="https://cgweave.com/en/industrial-cg-platform/api/">API Reference</a>
  ·
  <a href="https://cgweave.com/en/industrial-cg-platform/releases/">Release Notes</a>
</p>

## About This Branch

Blender is already a strong creative tool, but VFX production often needs more than beautiful viewport results. A real shot pipeline needs render data that can travel cleanly into compositing, lighting adjustments that remain controllable per shot, and output behavior that makes sense for artists, TDs, and render farms.

**Industrial CG Platform** is a production-oriented Blender VFX branch built for VFX studios, lighting artists, compositors, TDs, pipeline developers, and small teams — pushing Blender further toward real shot pipelines while staying close enough to upstream Blender that long-term maintenance remains practical.

Prebuilt packages for **Windows x64** and **Linux x86_64 (Beta)** are available on [GitHub Releases](https://github.com/RolandVyens/industrial-cg-platform/releases); full guides, workflow docs, and release history live on the [CGWeave documentation site](https://cgweave.com/en/industrial-cg-platform/).

## Branch Highlights

<table>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/en/industrial-cg-platform/features/deep-exr"><img src="doc/readme/features/deep-exr.webp" alt="Deep EXR Output" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/en/industrial-cg-platform/features/deep-exr">Deep EXR Output</a></h3>
      <p>Native Deep EXR output for Cycles on CPU and OptiX, rendering color or opacity with depth intervals for deep compositing in Nuke and other tools.</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/en/industrial-cg-platform/features/atmosphere-volume"><img src="doc/readme/features/atmosphere-volume.webp" alt="Real-Time Atmosphere Light Fog" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/en/industrial-cg-platform/features/atmosphere-volume">Real-Time Atmosphere Light Fog</a></h3>
      <p>Fast atmospheric scattering and volumetric light beams via the World shader's Atmosphere Volume node — supporting Point, Spot, Area, and Sun lights, procedural Density/Color, lightgroup volume passes, and Deep EXR.</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/en/industrial-cg-platform/features/exr-overscan"><img src="doc/readme/features/overscan.webp" alt="EXR Overscan" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/en/industrial-cg-platform/features/exr-overscan">EXR Overscan</a></h3>
      <p>Native EXR overscan support in Cycles, rendering extra pixels outside the camera frame for lens distortion, camera shake, and image transformations.</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/en/industrial-cg-platform/features/light-motion-blur"><img src="doc/readme/features/light-motion-blur.webp" alt="Light Motion Blur" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/en/industrial-cg-platform/features/light-motion-blur">Light Motion Blur</a></h3>
      <p>Shutter-time motion blur for animated Point, Spot, Area, and Sun lights using Blender's native Motion Blur and Steps controls, with Light Tree and Constant shutter support.</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/en/industrial-cg-platform/features/shadow-color"><img src="doc/readme/features/shadow-color.webp" alt="Shadow Color" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/en/industrial-cg-platform/features/shadow-color">Shadow Color</a></h3>
      <p>Artistic per-light and per-world shadow color control, tinting shadows without affecting the rest of the lighting.</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/en/industrial-cg-platform/features/lightgroup-lobe-passes"><img src="doc/readme/features/lightgroups.webp" alt="Lightgroup Lobe Passes" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/en/industrial-cg-platform/features/lightgroup-lobe-passes">Lightgroup Lobe Passes</a></h3>
      <p>Per-lightgroup diffuse, glossy, transmission, and volume passes with direct and indirect separation for fine-grained relighting control.</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/en/industrial-cg-platform/features/viewlayer-manager"><img src="doc/readme/features/viewlayer.webp" alt="ViewLayer Manager" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/en/industrial-cg-platform/features/viewlayer-manager">ViewLayer Manager</a></h3>
      <p>Qt-based ViewLayer management with presets, pass grouping, and batch ViewLayer operations from a dedicated manager window.</p>
    </td>
  </tr>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/en/industrial-cg-platform/features/mcp-server"><img src="doc/readme/features/mcp-server.webp" alt="Built-in MCP Server" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/en/industrial-cg-platform/features/mcp-server">Built-in MCP Server</a></h3>
      <p>Bundled Model Context Protocol server and bridge for Claude Desktop, Cursor, VS Code Copilot, and Codex — open <strong>MCP &gt; Configure...</strong> in the top bar to connect with no separate Python setup. <a href="doc/readme/mcp.md">Setup guide →</a></p>
    </td>
  </tr>
</table>

## Quick Start

- **Windows x64** — Download the ZIP from [Releases](https://github.com/RolandVyens/industrial-cg-platform/releases), extract it, and run `blender.exe`.
- **Linux x86_64 (Beta)** — Requires Rocky Linux 8 or newer (glibc 2.28+). Extract the `.tar.xz` archive and run `./industrial-cg-platform` (optional desktop menu entry via `./industrial-cg-platform --register`, requires `xdg-utils`).
- **AI / MCP Integration** — Open **MCP > Configure...** in the top bar to start the local bridge (`localhost:9877`) and register your client. See the [MCP setup guide](doc/readme/mcp.md).

## Documentation

- [User Guide](https://cgweave.com/en/industrial-cg-platform/guide/getting-started)
- [Features Reference](https://cgweave.com/en/industrial-cg-platform/features/deep-exr)
- [API Reference](https://cgweave.com/en/industrial-cg-platform/api/)
- [Release Notes](https://cgweave.com/en/industrial-cg-platform/releases/)
- [Development Tracking](https://cgweave.com/en/feature-tracking)
- [Industrial 3D Ecosystem](https://cgweave.com/en/)

## Building from Source

This repository preserves Blender's full upstream Git history. To build from source, clone with `GIT_LFS_SKIP_SMUDGE=1` and follow the [source checkout notes](doc/readme/source-history.md) to restore upstream Blender resources and pinned PyPI wheels before compiling.

- [Blender Build Instructions](https://developer.blender.org/docs/handbook/building_blender/)
- [Blender Developer Documentation](https://developer.blender.org/docs/)

## Support the Development

Industrial CG Platform is developed as production-focused open-source R&D. If this branch helps your studio, pipeline, or personal work, sponsorship helps fund source-level features that are difficult to build as small add-ons — such as render output behavior, deep data, Qt runtime integration, and pipeline documentation.

- [Support on Patreon](https://www.patreon.com/cw/RolandVyens)
- [Support on Afdian](https://www.ifdian.net/a/mogubobi2)

## License

Released under the Blender License, GNU GPL v3 or later.
Bundled third-party runtime components keep their own upstream license notices in the repository.

Copyright (C) 2026 RolandVyens
