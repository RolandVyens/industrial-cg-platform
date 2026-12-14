# Full-history source / 完整历史源码

`history/5.2.5` and `history/5.3.1` preserve Blender upstream ancestry. Binary packages are qualified separately and announced on the Releases page. Existing release tags and Releases are preserved.

这两条分支保留 Blender 官方祖先历史。安装包单独验收，发布状态以 Releases 页面为准；保留旧 Tag 和 Release。

## Clone without automatic LFS downloads / 先克隆 Git 历史

Install Git LFS. In PowerShell, use:

```powershell
$env:GIT_LFS_SKIP_SMUDGE = '1'
git clone --branch history/5.3.1 https://github.com/RolandVyens/industrial-cg-platform.git
$env:GIT_LFS_SKIP_SMUDGE = $null
cd industrial-cg-platform
git lfs install --local
```

In a POSIX shell, prefix the clone command with `GIT_LFS_SKIP_SMUDGE=1`. Select `history/5.2.5` for the LTS candidate. The branch does not depend on newly uploaded GitHub LFS payloads. Cloning with smudge skipped only obtains pointers; restore the resources below before building.

先安装 Git LFS，再按上例跳过自动下载。LTS 使用 `history/5.2.5`。源码候选不依赖新增的 GitHub LFS 实体；拿到指针后仍须恢复下面的资源。

## Restore the eight Qt wheels / 恢复 Qt 依赖

```sh
python build_files/utils/icp_restore_wheels.py
```

The helper downloads the eight pinned PyPI distributions, verifies their SHA-256 and length against `build_files/utils/icp_wheels.json`, then uses native Git LFS to populate the local cache and working files. It does not contact GitHub LFS. License notices and original source links remain under `release/extensions/system/blender_vfx_qt_runtime/`.

脚本从清单中固定的 PyPI 地址下载 8 个原版 wheel，逐个核对尺寸和 SHA-256，再通过原生 Git LFS 写入本机缓存并恢复文件。不会上传或下载 GitHub LFS 实体；许可证和上游链接仍在对应扩展目录。

## Restore Blender upstream resources / 恢复 Blender 官方资源

```sh
git -c lfs.url=https://projects.blender.org/blender/blender.git/info/lfs lfs fetch --exclude="tests/**,release/extensions/system/blender_vfx_qt_runtime/wheels/**" https://projects.blender.org/blender/blender.git HEAD
git lfs checkout
```

The endpoint and source are explicit: Blender upstream, not this repository's GitHub origin. This restores current non-test resources. Missing test data may be reported by checkout; it is optional for building the application. To restore current test data as well, repeat the fetch with `--exclude="release/extensions/system/blender_vfx_qt_runtime/wheels/**"`, then run checkout. Do not use an unqualified `git lfs pull` against GitHub.

这里明确从 Blender 官方端点恢复当前非测试资源，不从 ICP 的 GitHub origin 拉取。checkout 可能提示尚未下载测试文件；构建应用无需这些测试数据。需要当前测试数据时，按上面的第二种 exclude 范围再 fetch 和 checkout。不要直接对 GitHub origin 执行无来源限定的 `git lfs pull`。

ICP splash PNGs, including earlier ICP artwork in these reconstructed branches, are ordinary Git blobs with an exception only for `/release/datafiles/splash.png`. Private Photoshop editing-history metadata has been redacted; all other PNG chunks, including image and color data, are byte-identical to the build-source artwork. Official ancestor commits and other PNG filtering rules are unchanged. The fixed eight-wheel manifest also applies to the earlier ICP commits that introduced those same wheel versions. Official historical LFS objects remain upstream references; availability of every historical asset is not implied by current-source validation.

ICP 启动图（含早期 ICP 图）使用普通 Git，仅对该精确路径例外；只脱敏 Photoshop 编辑历史中的私有信息，其余 PNG 区块（含图像和颜色数据）与构建源逐字节相同。官方祖先和其他 PNG 的过滤规则不变。早期 ICP 提交采用相同版本的 8 个 wheel，也可按固定清单恢复。官方历史资源仍依赖上游；当前源码验证不等于验证了每个历史资源。

## Build / 构建

Follow the [Blender build instructions](https://developer.blender.org/docs/handbook/building_blender/) for the selected version and platform. After restoring resources, use native `make update` (`make.bat update` on Windows) to prepare matching dependencies. This retains Blender's official submodules and LFS fallback. Do not mix dependency branches across versions. A source ZIP does not replace a Git/LFS checkout.

按对应版本的官方构建说明准备工具链，先恢复资源，再运行原生依赖更新流程。保留了官方子模块和 LFS 回退逻辑，不要混用版本。源码 ZIP 不能代替完整 Git/LFS 工作副本。

The complete MCP Server and its dependencies are bundled in integrated Windows/Linux packages; the optional bridge is disabled by default. See [MCP installation and client setup](mcp.md). Source restore checks do not replace formal package or runtime acceptance.

Windows/Linux集成包已包含完整MCP Server与依赖；可选桥接默认关闭，按 [MCP 使用说明](mcp.md)启用。源码资源恢复检查不能替代正式包和运行验收。

Linux x86_64 uses the same restoration command, which selects `build_files/utils/icp_wheels.linux.json` automatically. The pinned Qt 6.9.3 wheels target glibc 2.28; the X11 bQt fork wheel and its source are ordinary Git files. Restore with Python 3.11 or newer. The existing trusted hydrated inputs can be reused after hash verification.

The approved ICP project MCP wheel and Linux application SVGs use exact ordinary-Git exceptions in `.gitattributes`. They are not restored from GitHub LFS. Other upstream and PySide/Qt resources retain the declared pinned restoration routes.
