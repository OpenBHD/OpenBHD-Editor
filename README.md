# OpenBHD Editor

[![Build and test](https://github.com/OpenBHD/OpenBHD-Editor/actions/workflows/build.yml/badge.svg)](https://github.com/OpenBHD/OpenBHD-Editor/actions/workflows/build.yml)

A native C++17 mission editor for *Delta Force: Black Hawk Down* and *Team Sabre*. It runs on Windows and Linux with X11 or Wayland. SDL3 handles windows and input. The editor draws its own controls and renders the scene on the CPU.

**In development.** Work on copies. Some tools from the earlier editor are still missing. See [Port status](STATUS.md).

## Open a mission

1. Download a [successful build](https://github.com/OpenBHD/OpenBHD-Editor/actions/workflows/build.yml) for your platform. Extract both archives.
2. Start the executable inside **OpenBHD-Editor/dist**. On Linux install SDL3, FreeType, Fontconfig and a system font.
3. Select **Open campaign**, choose your installed game folder and pick a mission. Team Sabre maps require the expansion.
4. Press **Ctrl+Shift+S** and choose a new BMS filename in a writable folder. Keep its script and terrain files alongside it. The game archives stay unchanged.

Place the editor beside the OpenBHD and OpenBHD-Launcher folders to launch from the [launcher](https://github.com/OpenBHD/OpenBHD-Launcher). Use **F5** on a saved campaign copy for a solo playtest. Set `OPENBHD_CLIENT` to the executable path if you installed the game client elsewhere.

## Controls

| Action | Control |
| --- | --- |
| Orbit, pan, zoom | Right drag, middle drag, mouse wheel |
| Select multiple objects | Ctrl+click or Shift+drag |
| Find by type, name or serial | Ctrl+F |
| Find a command | Ctrl+K |
| Focus selection | F |
| Copy, paste, duplicate | Ctrl+C, Ctrl+V, Ctrl+D |
| Undo, redo | Ctrl+Z, Ctrl+Y |
| Edit the saved mission script | Ctrl+E |
| Return to the scene | Esc |

Use **View** for split view and the minimap. Use **Terrain** for elevation, water and terrain undo. Use **Appearance** to switch palettes or customize colors.

## Tools

- **Events** edits triggers, actions and timing. Apply your changes, then save the mission.
- **Model viewer** previews a scene model. **Benchmark** measures how quickly the editor draws the scene.
- **Texture editor** paints uncompressed 24-bit and 32-bit BMP and TGA files.
- **Sound editor** trims, normalizes and fades 16-bit PCM WAV audio. Both media editors save copies beside the originals.

For read-only mission inspection and screenshots, see [MCP setup](MCP.md). Normal launches keep MCP off.

## Build on Linux

Clone [OpenBHD](https://github.com/OpenBHD/OpenBHD) beside this checkout. On Ubuntu 26.04 run

```sh
sudo apt install curl g++ pkg-config libsdl3-dev libfontconfig-dev libfreetype-dev fonts-dejavu-core
sh tools/fetch_json.sh deps
OPENBHD_ENGINE=../OpenBHD JSON_INCLUDE=deps sh build.sh
sh test.sh
dist/OpenBHD-Editor "/path/to/game" BH01
```

## Build on Windows

In an MSYS2 UCRT64 shell, install the 64-bit GCC toolchain, curl and tar. Use the same sibling checkouts.

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-gcc curl tar
sh tools/fetch_sdl_mingw.sh sdk
sh tools/fetch_json.sh deps
OPENBHD_ENGINE=../OpenBHD JSON_INCLUDE=deps SDL3_MINGW=sdk/x86_64-w64-mingw32 sh build.sh
dist/OpenBHD-Editor.exe "C:/Games/Delta Force Black Hawk Down" BH01
```

Omit the JSON download and `JSON_INCLUDE` to build without MCP. Omit `OPENBHD_ENGINE` for a standalone object editor without campaign import.

## License

[MIT](LICENSE). [Lucide icon licenses](LICENSE-icons.txt). [JSON license](LICENSE-json.txt). This independent project includes no retail game data and is unaffiliated with the game's owners. Development uses AI assistance including GPT 6.3 Astra and other models.
