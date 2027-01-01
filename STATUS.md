# Editor status

The editor is a development build. Use a project folder outside the game installation. Keep backups of the BMS and its companion files.

| Area | Working today | Still needed |
| --- | --- | --- |
| Missions | Campaign import, new missions, BMS v17, player starts, waypoints, destinations, areas | Recovery if a save fails between related files |
| Scene | Object search, group transforms, reusable compounds and path placement | A shared library across projects |
| Terrain | Sculpting, smoothing, leveling, tint, three material layers and water level | Weather, sky and lighting controls |
| Rendering | Software, OpenGL 3.3 and Vulkan | GPU compositing without synchronous readback |
| Workspace | Resizable inspector, split views, one detached camera, shortcuts, palettes and lessons | Arbitrary panel docking and saved workspaces |
| Logic | WAC scripts, event editing, actor watches, breakpoints and objective history | Full simulation of every retail event |
| Art | Installed model preview, OBJ editing, rigid animation, BMP and TGA paint, normal and roughness maps | Skeletal animation, more mesh formats and material assignment |
| Sound and film | WAV editing, voice export, introductory and victory cameras, mission dialogue | Full in-game sequence review across both campaigns |
| Projects | Optional local Git checkpoints and non-destructive restore | Dependency management and mod packaging |
| Testing | Solo launch, editor benchmark, simulation trace and frame capture | Multiplayer playtests and complete campaign runs |
| MCP | Read-only, private editing and live sessions, screenshots and simulation | Automation for every asset panel and project tool |

Local checks cover Linux with synthetic projects and installed campaign files. The Windows build is cross-compiled. Windows runtime and native Wayland still need independent testing. See [Testing](docs/testing.md) to repeat the checks.
