# ICP Blender MCP bridge

Derived from Blender Lab blender_mcp, maintained for Industrial CG Platform.

- Upstream: https://projects.blender.org/lab/blender_mcp
- Upstream revision: `dbbf836ad4b1025f14a2b3b504c43903f39e0b04`
- ICP source: https://github.com/RolandVyens/industrial-cg-platform-mcp
- ICP revision: `78be10015af32fbe63e221a2f9bebca6b444aa4a`
- Bridge source directory: `addon/blender_mcp_addon/`
- License: GPL-3.0-or-later; see LICENSE. Original Blender Authors headers are preserved.

The bridge is bundled but disabled by default. Enable MCP (Industrial CG Platform) in Edit > Preferences > Add-ons. Allow Online Access before starting the bridge; Auto Start follows the upstream preference. The complete integrated Windows/Linux package includes Server 1.0.4 and dependencies in its root mcp directory; no separate installation is required. Configure cancels pending startup for this session. With Auto Start still enabled, the bridge may start on the next Blender launch. Standalone bridge installations require the matching external server.
