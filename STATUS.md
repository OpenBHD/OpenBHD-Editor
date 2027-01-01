# Editor status

The editor is a development build. Use a project folder outside the game installation. Keep backups of the BMS and its companion files.

| Area | Working today | Still needed |
| --- | --- | --- |
| Missions | Campaign import, new missions, BMS v17, player starts, waypoints, destinations, areas | Recovery if a save fails between related files |
| Scene | Object search, group transforms, reusable compounds and path placement | A shared library across projects |
| Terrain | Sculpting, smoothing, leveling, tint, three material layers, water level and sky presets with fog | Animated clouds and lighting transitions |
| Rendering | Software, OpenGL 3.3 and Vulkan | GPU compositing without synchronous readback |
| Workspace | Three layout presets, dual cameras, saved viewpoints, detachable tools or camera, editable toolbar, shortcuts, palettes and lessons | Multiple detached windows and arbitrary panel docking |
| Navigation | AIN editing, zone and seed generation, collision previews, link repair | Confirm AI path choices in Classic |
| Logic | WAC scripts, event editing, actor watches, breakpoints and objective history | Full simulation of every retail event |
| Art | Installed model preview, mesh editing, FBX and OBJ import, material previews, rigid animation, BMP and TGA paint, normal and roughness maps | Skeletal animation, per-face materials and texture export |
| Sound and film | WAV editing, voice export, introductory and victory cameras, mission dialogue | Full in-game sequence review across both campaigns |
| Projects | Optional local Git checkpoints and non-destructive restore, loose Classic export, exact dependency versions and mod ZIPs | Packaging across filesystems without hard links |
| Testing | Viewport and fullscreen solo play with pause and stepping, external launch, editor benchmark, simulation trace and frame capture | Multiplayer playtests and complete campaign runs |
| MCP | Read-only, private editing and live sessions, scoped tools, asset previews, dialogue, mod packages and navigation | Project history automation |

Local checks cover Linux with synthetic projects and installed campaign files. The Windows build is cross-compiled. Viewport and fullscreen controls were checked on a headless Wayland desktop. Windows runtime testing is still needed. See [Testing](docs/testing.md) to repeat the checks.
