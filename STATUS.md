# Editor status

The editor is a development build. Use a project folder outside the game installation. Keep backups of the BMS and its companion files.

| Area | Working today | Still needed |
| --- | --- | --- |
| Missions | Campaign import, new missions, BMS v17, player starts, waypoint orders, map heatmaps, destinations, areas, staged saves and rollback | Automatic recovery after power loss |
| Scene | Object search, group transforms, reusable compounds and path placement | A shared library across projects |
| Terrain | Sculpting, smoothing, leveling, tint, three material layers, water level and sky presets with fog | Animated clouds and lighting transitions |
| Rendering | Software, OpenGL 3.3 and Vulkan | GPU compositing without synchronous readback |
| Workspace | Three layout presets, dual cameras, saved viewpoints, detachable inspector, map and camera with window memory, command palette, editable toolbar, shortcuts and lessons | Arbitrary panel docking |
| Navigation | AIN editing, zone and seed generation, collision previews, link repair | Confirm AI path choices in Classic |
| Logic | WAC scripts, event editing, actor watches, breakpoints and objective history | Full simulation of every retail event |
| Art | Installed model preview, whole-part editing, FBX and OBJ import, static GLB export, material previews, rigid animation, BMP and TGA paint, PBR painting and export | Skeletal animation, per-face materials and layered material projects |
| Sound and film | WAV editing, voice export, introductory and victory cameras, mission dialogue | Full in-game sequence review across both campaigns |
| Projects | Optional local Git checkpoints and non-destructive restore, loose Classic export, exact dependency versions and mod ZIPs | Packaging across filesystems without hard links |
| Testing | Viewport and fullscreen solo play with pause and stepping, external launch, editor and mission benchmarks, simulation trace and frame capture | Multiplayer playtests and complete campaign runs |
| MCP | Read-only, private editing and live sessions, scoped tools, procedural models, asset previews, dialogue, mod packages and navigation | Project history automation |

Local checks cover Linux with synthetic projects and installed campaign files. The Windows build is cross-compiled. Viewport and fullscreen controls were checked on a headless Wayland desktop. Window restoration was checked on X11, headless Wayland and Wine. Native Windows and physical multi-monitor checks are still needed. See [Testing](docs/testing.md) to repeat the checks.
