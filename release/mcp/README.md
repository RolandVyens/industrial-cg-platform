# Bundled ICP MCP Server

Prepare the isolated dependency payload before configuring the release:

```text
python build_files/utils/make_icp_mcp_bundle.py --output /absolute/new/bundle --uv /path/to/uv
cmake -DICP_MCP_BUNDLE_DIR=/absolute/new/bundle ...
```

The helper installs the pinned dependencies and the included GPL project wheel
into a separate directory, using the release-compatible Python 3.13 on Windows.
It records per-file hashes and distribution licenses. The public source wheel is
ordinary Git data, not an uploaded GitHub LFS object. Source and attribution:
https://github.com/RolandVyens/industrial-cg-platform-mcp
