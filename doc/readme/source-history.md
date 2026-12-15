# Full-History Source Checkout

[简体中文说明](#完整历史源码获取说明)

`main` (current latest line, 5.3.x) and `release/5.2-lts` (5.2 LTS line) preserve Blender's full upstream Git ancestry. Prebuilt binary packages are qualified separately and published on the [Releases](https://github.com/RolandVyens/industrial-cg-platform/releases) page; earlier release tags and packages remain preserved.

## 1. Clone Without Automatic LFS Downloads

Install Git LFS, then clone with LFS smudge skipped so Git does not attempt to pull upstream objects from GitHub LFS.

In PowerShell:

```powershell
$env:GIT_LFS_SKIP_SMUDGE = '1'
git clone --branch main https://github.com/RolandVyens/industrial-cg-platform.git
$env:GIT_LFS_SKIP_SMUDGE = $null
cd industrial-cg-platform
git lfs install --local
```

In a POSIX shell, prefix `git clone` with `GIT_LFS_SKIP_SMUDGE=1`. Use `release/5.2-lts` for the LTS branch. Because cloning with smudge skipped leaves LFS pointers in place, restore the resources below before building.

## 2. Restore Pinned Qt Wheels

Requires Python 3.11 or newer:

```sh
python build_files/utils/icp_restore_wheels.py
```

- On **Windows**, this reads `build_files/utils/icp_wheels.json` (eight pinned PyPI distributions).
- On **Linux x86_64**, the same command automatically selects `build_files/utils/icp_wheels.linux.json` (pinned Qt 6.9.3 wheels targeting Rocky Linux 8+ / glibc 2.28; the X11 bQt fork wheel and source are ordinary Git files).

The script downloads the pinned wheels from PyPI, verifies every file's length and SHA-256 hash, and populates the local Git LFS cache and working tree without contacting GitHub LFS. Existing trusted hydrated inputs can be reused after hash verification. License notices and upstream links remain under `release/extensions/system/blender_vfx_qt_runtime/`.

## 3. Restore Blender Upstream Resources

Fetch current non-test resources directly from Blender upstream (not this repository's GitHub origin):

```sh
git -c lfs.url=https://projects.blender.org/blender/blender.git/info/lfs lfs fetch --exclude="tests/**,release/extensions/system/blender_vfx_qt_runtime/wheels/**" https://projects.blender.org/blender/blender.git HEAD
git lfs checkout
```

`git lfs checkout` may note that optional test data is not downloaded; it is not required to build Blender. To fetch current test data as well, repeat the fetch with `--exclude="release/extensions/system/blender_vfx_qt_runtime/wheels/**"` and run `git lfs checkout`. Do not run an unqualified `git lfs pull` against GitHub.

### Ordinary-Git Exceptions

- `/release/datafiles/splash.png` (ICP splash artwork, with private Photoshop editing history redacted and all image/color chunks preserved byte-for-byte), the approved ICP project MCP wheel, the Linux bQt fork/source, and the Linux application SVGs use exact ordinary-Git exceptions in `.gitattributes` and do not pull from GitHub LFS.
- All other upstream Blender and PySide/Qt assets retain their declared LFS and pinned restoration routes. Historical upstream LFS objects remain upstream references.

## 4. Build

Follow the [Blender Build Instructions](https://developer.blender.org/docs/handbook/building_blender/) for the matching version and OS. After restoring resources, run Blender's native `make update` (`make.bat update` on Windows) to prepare submodules and precompiled libraries. Do not mix dependency branches across Blender versions, and do not substitute a GitHub source ZIP for a Git/LFS checkout.

Integrated Windows and Linux packages include the complete MCP server and dependencies; the optional bridge is disabled by default (see the [MCP setup guide](mcp.md)). Source restoration checks do not replace formal package or runtime qualification.

---

# 完整历史源码获取说明

[English Guide](#full-history-source-checkout)

`main`（当前最新主线，5.3.x）与 `release/5.2-lts`（5.2 LTS 长期维护线）保留 Blender 的完整上游 Git 祖先历史。预编译安装包单独验收并发布在 [Releases](https://github.com/RolandVyens/industrial-cg-platform/releases) 页面，历史 Tag 与 Release 保持不变。

## 1. 跳过自动 LFS 下载并克隆仓库

先安装 Git LFS，再按以下方式克隆，避免客户端向 GitHub LFS 拉取上游大文件。

PowerShell：

```powershell
$env:GIT_LFS_SKIP_SMUDGE = '1'
git clone --branch main https://github.com/RolandVyens/industrial-cg-platform.git
$env:GIT_LFS_SKIP_SMUDGE = $null
cd industrial-cg-platform
git lfs install --local
```

在 POSIX Shell 中可在 `git clone` 前加上 `GIT_LFS_SKIP_SMUDGE=1`；LTS 版本请选择 `release/5.2-lts`。跳过 smudge 克隆后工作区仅包含 LFS 指针，构建前请先按下面两步恢复资源。

## 2. 恢复固定版本的 Qt 依赖

需要 Python 3.11 或更高版本：

```sh
python build_files/utils/icp_restore_wheels.py
```

- **Windows** 自动使用 `build_files/utils/icp_wheels.json`（8 个固定版本的原版 PyPI wheel）。
- **Linux x86_64** 自动切换至 `build_files/utils/icp_wheels.linux.json`（面向 Rocky Linux 8 及以上 / glibc 2.28 的 Qt 6.9.3 wheel；X11 bQt fork wheel 与源码以普通 Git 文件存储）。

脚本从清单指定的 PyPI 地址下载并逐个校验长度和 SHA-256，再通过原生 Git LFS 写入本机缓存并检出工作文件，不访问 GitHub LFS。本机已有的可信同字节文件在校验哈希后可复用。许可证与上游链接保留在 `release/extensions/system/blender_vfx_qt_runtime/`。

## 3. 恢复 Blender 官方资源

从 Blender 上游 LFS 端点（而非本仓库 GitHub origin）恢复当前非测试资源：

```sh
git -c lfs.url=https://projects.blender.org/blender/blender.git/info/lfs lfs fetch --exclude="tests/**,release/extensions/system/blender_vfx_qt_runtime/wheels/**" https://projects.blender.org/blender/blender.git HEAD
git lfs checkout
```

`git lfs checkout` 可能提示未下载可选测试数据，构建应用本身不需要测试集。如需一并恢复当前测试数据，可将 `--exclude` 改为 `"release/extensions/system/blender_vfx_qt_runtime/wheels/**"` 后再执行 `fetch` 与 `checkout`。请勿直接对 GitHub origin 执行无来源限定的 `git lfs pull`。

### 普通 Git 路径例外

- ICP 启动图 `/release/datafiles/splash.png`（仅脱敏 Photoshop 私有编辑历史，图像与色彩区块逐字节一致）、经批准的 ICP MCP wheel、Linux bQt fork/源码以及 Linux 应用图标 SVG 在 `.gitattributes` 中采用精确路径的普通 Git 例外，不依赖 GitHub LFS。
- 其余官方 Blender 与 PySide/Qt 资源均保留各自声明的 LFS 与清单恢复路径；官方历史 LFS 对象仍依赖上游维护。

## 4. 构建

按对应版本与操作系统的 [Blender 官方构建说明](https://developer.blender.org/docs/handbook/building_blender/) 准备工具链。完成上述资源恢复后，再运行原生 `make update`（Windows 为 `make.bat update`）拉取匹配依赖与子模块。请勿跨版本混用依赖分支，也不要用源码 ZIP 代替完整 Git/LFS 工作副本。

Windows 与 Linux 集成包已内置完整 MCP 服务器与依赖，可选桥接默认关闭（详见 [MCP 使用说明](mcp.md)）。源码资源恢复检查不能替代正式安装包与运行时验收。
