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
  A Blender-based production platform for advanced VFX workflows.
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

## Download and Launch

[5.3.1](https://github.com/RolandVyens/industrial-cg-platform/releases/tag/industrial-cg-platform-5.3.1-r4) and [5.2.5 LTS](https://github.com/RolandVyens/industrial-cg-platform/releases/tag/industrial-cg-platform-5.2.5-r4) both include Windows and Linux packages.

- **Windows x64** — Extract the ZIP and run `blender.exe`.
- **Linux x86_64 (Beta)** — Requires glibc 2.28 or newer. Extract the archive ending in `-linux-x64-beta.tar.xz` and run `./industrial-cg-platform` from the extracted folder. For optional desktop registration, install `xdg-utils` and run `./industrial-cg-platform --register`.

## Platform Highlights

- **Environment Fog** — Use the **Atmosphere Volume** node in the World shader for scattering and absorption with Point, Spot, Area and Sun lights. It supports procedural Density and Color inputs, lightgroup volume passes, and Alpha-only, Simple and Physical Deep EXR output on CPU and OptiX.
- **Light Motion Blur** — Sample animated Point, Spot, Area and Sun lights over the shutter interval, including transforms and supported light and shader parameters. Use Blender's existing object Motion Blur and Steps controls. Area portals are excluded.
- **Built-in MCP** — Connect Claude Desktop, Cursor, VS Code Copilot or Codex to Blender. Both platforms include the MCP server (`icp-blender-mcp` 1.0.6), its dependencies and the bridge. No separate Python or server installation is needed.

The **MCP** menu is always available in the top bar. The bridge is disabled by default. Opening **MCP > Configure...** enables the add-on without starting the bridge. With **Allow Online Access** enabled, click **Start** to listen on `localhost:9877`, then **Add** or **Copy Config** for your client. To keep startup manual on future launches, turn off **Auto Start** before saving preferences. See the [MCP setup guide](doc/readme/mcp.md).

<table>
  <tr>
    <td width="180" align="center" valign="middle">
      <a href="https://cgweave.com/en/industrial-cg-platform/features/deep-exr"><img src="doc/readme/features/deep-exr.webp" alt="Deep EXR Output" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/en/industrial-cg-platform/features/deep-exr">Deep EXR Output</a></h3>
      <p>Native Deep EXR output for Cycles on CPU and OptiX, for deep compositing in Nuke and other tools.</p>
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
      <a href="https://cgweave.com/en/industrial-cg-platform/features/lightgroup-lobe-passes"><img src="doc/readme/features/lightgroups.webp" alt="Lightgroup Lobe Passes" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/en/industrial-cg-platform/features/lightgroup-lobe-passes">Lightgroup Lobe Passes</a></h3>
      <p>Per-lightgroup diffuse, glossy, transmission, and volume passes with direct and indirect separation for fine-grained relighting control.</p>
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
      <a href="https://cgweave.com/en/industrial-cg-platform/features/viewlayer-manager"><img src="doc/readme/features/viewlayer.webp" alt="ViewLayer Manager" width="160"></a>
    </td>
    <td valign="middle">
      <h3><a href="https://cgweave.com/en/industrial-cg-platform/features/viewlayer-manager">ViewLayer Manager</a></h3>
      <p>Qt-based ViewLayer management with presets, pass grouping, and batch ViewLayer operations from a dedicated manager window.</p>
    </td>
  </tr>
</table>

## Documentation

- [User Guide](https://cgweave.com/en/industrial-cg-platform/guide/getting-started)
- [Features Reference](https://cgweave.com/en/industrial-cg-platform/features/deep-exr)
- [API Reference](https://cgweave.com/en/industrial-cg-platform/api/)
- [Release Notes](https://cgweave.com/en/industrial-cg-platform/releases/)
- [Development Tracking](https://cgweave.com/en/feature-tracking)
- [Industrial 3D Ecosystem](https://cgweave.com/en/)

## Repository Notes

This repository preserves Blender's upstream history. To build Industrial CG Platform from source, clone with `GIT_LFS_SKIP_SMUDGE=1` and follow the [source checkout notes](doc/readme/source-history.md) to restore Blender resources and pinned PyPI wheels before building.

- [Blender Build Instructions](https://developer.blender.org/docs/handbook/building_blender/)
- [Blender Developer Documentation](https://developer.blender.org/docs/)

## Support the Development

Industrial CG Platform is developed as production-focused open-source R&D.

- [Support on Patreon](https://www.patreon.com/cw/RolandVyens)
- [Support on Afdian](https://www.ifdian.net/a/mogubobi2)

## License

Released under the Blender License, GNU GPL v3 or later.
Bundled third-party runtime components keep their own upstream license notices in the repository.

Copyright (C) 2026 RolandVyens
