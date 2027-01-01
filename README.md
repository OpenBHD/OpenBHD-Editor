# OpenBHD Editor

[![Build and test](https://github.com/OpenBHD/OpenBHD-Editor/actions/workflows/build.yml/badge.svg)](https://github.com/OpenBHD/OpenBHD-Editor/actions/workflows/build.yml)

A native C++17 mission editor for *Delta Force: Black Hawk Down* and *Team Sabre*. It runs on Windows and Linux with X11 or Wayland. The viewport tries Vulkan, OpenGL and software in that order. SDL3 handles windows and input.

![Marka Breakdown in the native editor with the terrain brush and player start inspector](docs/editor.webp)

**0.2.0 is a development preview.** Work on copies and keep a backup of your mission folder. [Release notes](docs/releases/0.2.0.md) · [Changelog](CHANGELOG.md) · [Known limitations](STATUS.md) · [Contributor tasks](TODO.md)

## Downloads

[Editor screenshots and setup](https://openbhd.github.io/editor.html) · [Release 0.2.0](https://github.com/OpenBHD/OpenBHD-Editor/releases/tag/v0.2.0)

| Platform | Recommended | Alternatives |
| --- | --- | --- |
| Windows x64 | [Installer](https://github.com/OpenBHD/OpenBHD-Editor/releases/download/v0.2.0/OpenBHD-Editor-Setup-x64.exe) | [Portable ZIP](https://github.com/OpenBHD/OpenBHD-Editor/releases/download/v0.2.0/OpenBHD-Editor-Windows-x64.zip) |
| Linux x64 | [AppImage](https://github.com/OpenBHD/OpenBHD-Editor/releases/download/v0.2.0/OpenBHD-Editor-x86_64.AppImage) | [Flatpak](https://github.com/OpenBHD/OpenBHD-Editor/releases/download/v0.2.0/org.openbhd.Editor.flatpak) · [Portable ZIP](https://github.com/OpenBHD/OpenBHD-Editor/releases/download/v0.2.0/OpenBHD-Editor-Linux-x64.zip) |

[SHA-256 checksums](https://github.com/OpenBHD/OpenBHD-Editor/releases/download/v0.2.0/SHA256SUMS) · [Installation guide](docs/desktop.md) · [All releases](https://github.com/OpenBHD/OpenBHD-Editor/releases)

## Open a mission

1. Install Black Hawk Down. To open Team Sabre maps, install the expansion too.
2. Install the editor or launch the AppImage. For a portable ZIP, extract it and run the editor in **OpenBHD-Editor/dist**.
3. Choose **Select BHD folder** or drop the installation folder into the window. Pick a campaign mission or open a loose BMS with **Ctrl+O**.
4. Press **Ctrl+Shift+S** and choose a new BMS filename in a writable folder. Keep its script and terrain files alongside it. The game archives stay unchanged.

For a fresh project choose **New mission**, **New map** or **New mod**. Pick a terrain, enter a title and save to an empty project folder. Maps can start with a level building site. Mods include an assets folder and a manifest.

Place the editor beside the OpenBHD and OpenBHD-Launcher folders to launch from the [launcher](https://github.com/OpenBHD/OpenBHD-Launcher). Use **F5** on a saved campaign copy for a solo playtest. Set `OPENBHD_CLIENT` to the executable path if you installed the game client elsewhere.

## Play in the editor

Press **F7** to try your current edits or **Shift+F7** to start fullscreen. Click the scene to look around. Press **P** to pause, **F10** to advance 50 ms or **F6** to restart. **F11** switches views. **Shift+F5** returns to editing.

| Classic split view | First-person playtest |
| --- | --- |
| [![Object tree beside perspective and map views](docs/classic.webp)](docs/classic.webp) | [![Marka Breakdown from the mounted gun with the objective monitor open](docs/playtest.webp)](docs/playtest.webp) |

The development build adds Vulkan rendering and sound to solo playtests. The 0.2.0 download still uses software rendering and has no playtest audio. See [playtest controls](docs/guide.md#playtest-a-mission) and [navigation tools](docs/navigation.md).

To watch two locations at once, choose **Dual cameras** in **Window**. Save up to three [workspace layouts](docs/guide.md#arrange-the-workspace) with different pane sizes, minimap positions and tool panels.

## Controls

| Action | Control |
| --- | --- |
| Orbit, pan, zoom | Right drag, middle drag, mouse wheel |
| Select multiple objects | Ctrl+click or Shift+drag |
| Find by type, name or serial | Ctrl+F |
| Open the command palette | Ctrl+K |
| Edit the highlighted shortcut | Tab in the palette |
| Focus selection | F |
| Copy, paste, duplicate | Ctrl+C, Ctrl+V, Ctrl+D |
| Paste at the center of the view | Ctrl+Shift+V |
| Next or previous property | Tab, Shift+Tab |
| Undo, redo | Ctrl+Z, Ctrl+Y |
| Edit the mission script | Ctrl+E |
| Return to the scene | Esc |

Open **Help** for tutorials and keyboard settings. Use **Appearance** to switch palettes or customize colors. See the [editor guide](docs/guide.md) for camera controls, split views and terrain editing.

## Tools

| Waypoint orders | Object density | Mission profiler |
| --- | --- | --- |
| [![Route and arrival settings](docs/waypoints.webp)](docs/routes.md) | [![Map heatmap](docs/heatmaps.webp)](docs/atlas.md) | [![Frame timing chart](docs/profiler.webp)](docs/atlas.md#measure-performance) |

- [Map editor](docs/atlas.md) starts a mission on installed terrain, places objects and shows density, slope and elevation.
- [Waypoints](docs/routes.md) shows route direction and sets speed changes, holds and timed stops.

- **Scene tools** moves groups, stores compounds and places repeated pieces along a path.
- **Terrain brush** sculpts, smooths and paints the ground.
- **Mission debugger** pauses on events and tracks actors and objectives.
- **Cinematics** sets up camera shots, subtitles and voice cues.
- **Local history** saves optional Git checkpoints and restores copies. See [how to keep versions](docs/guide.md#keep-local-versions).
- **Events** edits triggers, actions and timing. Apply your changes, then save the mission.
- [Model editor](docs/model.md) edits whole parts, imports OBJ and FBX, animates rigid objects and exports static GLB replacements. Try the [water tower recipe](docs/assets-mcp.md#assemble-a-model).
- [Navigation](docs/navigation.md) edits AIN nodes, fills patrol zones and repairs links.
- [Graphics and weather](docs/weather.md) previews dawn, daylight, dusk and night. Set visibility in metres.
- **Dialogue** pairs subtitles and [voice recordings](docs/media.md) with mission events.
- [Classic export](docs/classic.md) prepares an Instant Action copy for local testing.
- [Benchmark](docs/atlas.md#measure-performance) graphs editor and mission frame times. Compare a baseline or copy the samples as CSV.
- [Texture editor](docs/media.md) paints color, height, roughness and metalness. Export a six-map PBR set.
- **Sound editor** trims, normalizes and fades 16-bit PCM WAV audio. See [Textures and dialogue](docs/media.md) for material settings and voice export.

The optional [MCP server](MCP.md) can inspect missions, take screenshots and edit separate copies or share a live editor window. Normal launches keep it off.

## Build on Linux

Clone [OpenBHD](https://github.com/OpenBHD/OpenBHD) and [OpenBHD-Renderer](https://github.com/OpenBHD/OpenBHD-Renderer) beside this checkout. On Ubuntu 26.04 run

```sh
sudo apt install git python3 curl g++ glslang-tools pkg-config libsdl3-dev libfontconfig-dev libfreetype-dev fonts-dejavu-core
sh tools/fetch_json.sh deps
OPENBHD_ENGINE=../OpenBHD OPENBHD_RENDERER=../OpenBHD-Renderer JSON_INCLUDE=deps sh build.sh
sh test.sh
dist/OpenBHD-Editor "/path/to/game" BH01
```

## Build on Windows

In an MSYS2 UCRT64 shell, install the 64-bit GCC toolchain, curl and tar. Use the same sibling checkouts.

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-glslang python curl tar
sh tools/fetch_sdl_mingw.sh sdk
sh tools/fetch_json.sh deps
OPENBHD_ENGINE=../OpenBHD OPENBHD_RENDERER=../OpenBHD-Renderer JSON_INCLUDE=deps SDL3_MINGW=sdk/x86_64-w64-mingw32 sh build.sh
dist/OpenBHD-Editor.exe "C:/Games/Delta Force Black Hawk Down" BH01
```

Vulkan builds require `glslangValidator` on your path. Set `GPU=1` to require it or `GPU=0 OPENGL=0` for software only. Keep the shader files beside the executable. Omit `OPENBHD_RENDERER` for software playtests.

For FBX and other optional formats, run `sh tools/build_assimp.sh deps/assimp` and set `ASSIMP_ROOT` to the absolute path of that directory before building.

Omit the JSON download and `JSON_INCLUDE` to build without MCP. Omit `OPENBHD_ENGINE` for a standalone object editor without campaign import.

See [Testing](docs/testing.md) for sanitizer, coverage, fuzz and rendering checks.

## License

[MIT](LICENSE). [Lucide icon licenses](LICENSE-icons.txt). [JSON license](LICENSE-json.txt). This independent project includes no retail game data and is unaffiliated with the game's owners. Development uses AI assistance including GPT 6.3 Astra and other models.

[Open issues](https://github.com/OpenBHD/OpenBHD-Editor/issues) · [How to contribute](CONTRIBUTING.md)
