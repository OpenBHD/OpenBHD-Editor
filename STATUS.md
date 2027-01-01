# Native port status

The native editor is a preview. The original campaign data belongs in the game installation.

| Area | Available | Remaining |
| --- | --- | --- |
| Mission files | BMS v17, installed campaign import, atomic file replacement | Full project migration and recovery across related files |
| Rendering | Software, OpenGL 3.3 and Vulkan scene rendering | GPU compositing without synchronous readback, lighting and weather controls |
| Camera | Orbit, pan, zoom, focus, grid, top view, minimap, adjustable horizontal and vertical splits, three bookmarks and a detached camera | Multiple detached panels and saved camera layouts |
| Objects | Selection, transforms, duplicate, delete, copy, paste, assignments and behavior fields | Cross-mission library, reusable compounds and path placement |
| Terrain | Ground overlays, detail maps, height brush, water and terrain history | Paint layers and material authoring |
| Scripting | WAC editing, event triggers, actions and timing | Live breakpoints, watches and objective timeline |
| Assets | Installed terrain and model preview, BMP and TGA paint, WAV editing | Model import, PBR authoring, animation, voice cues and cinematics |
| Testing | Solo playtest launch and viewport benchmark | Co-op configuration, mission trace and retail comparison |
| Workspace | Classic and modern palettes, custom colors, resizable inspector, shortcuts, welcome screen and seven lessons | General panel docking and layout presets |
| Automation | MCP inspection, PNG capture, object and event edits, terrain, WAC and copy saves | Live GUI session control, simulation and mod packaging |

Standalone BMS files need matching scene data for textured geometry. Keep the base record, script and land files with the mission. Test on backups. Windows runtime and Wayland integration still need independent checks.
