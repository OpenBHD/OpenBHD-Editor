# Testing the editor

Use a clean checkout on Linux. Install the packages in [Build on Linux](../README.md#build-on-linux) along with Clang, LLVM, Clang Tools, Git and Python 3. Run these commands from the editor checkout.

```sh
export OPENBHD_ENGINE=../OpenBHD JSON_INCLUDE=deps
sh tools/fetch_json.sh deps
sh test.sh
sh tests/gpu.sh
sh tests/fuzz.sh
python3 tools/quality.py
```

The software test run uses dummy video and audio drivers. It instruments the editor with AddressSanitizer and UndefinedBehaviorSanitizer, enables leak detection and reports LLVM line, region, function and branch coverage. Use `JOBS=2` to reduce peak compiler memory. The coverage goal is 85% of instrumented editor lines. GPU tests run separately and require working offscreen OpenGL and Vulkan drivers.

The fuzzer mutates synthetic mission records and arbitrary bytes. Set `RUNS=100000` for a longer run. Keep any failing input and the sanitizer trace to reproduce a failure.

## Installed campaigns

Run these checks on a machine with the game and Team Sabre installed. Supply the absolute game directory. Use SDL 3.4 or later for PNG capture.

```sh
python3 tools/quality.py "$GAME"
sh tests/gpu.sh "$GAME"
OPENBHD_RENDERER=../OpenBHD-Renderer sh build.sh
python3 tests/mcp.py dist/OpenBHD-Editor "$GAME"
python3 tests/live.py dist/OpenBHD-Editor "$GAME"
```

The local run adds campaign import, scene picking, simulated events and live MCP requests. It checks successful edits and rejected requests in temporary workspaces. Run the live test with `--isolated-x11` only on a private X display with xdotool installed. It sends keyboard input.

Report the editor revision, platform, driver, campaign code and steps to reproduce. Remove personal paths from logs. Keep game archives, missions and save files out of public reports.

## Coverage baseline

| Linux software suite | Lines | Functions | Branches |
| --- | ---: | ---: | ---: |
| Installed campaigns and synthetic projects | 88.99% | 91.19% | 71.66% |

The installed campaign run enforces 85% line coverage for the instrumented editor source. The public workflow runs without game data. These numbers exclude graphics drivers, the separate GPU builds, test code, the campaign export helper and the OpenBHD engine. They measure code execution, not mission completion.

Run `sh tools/lint.sh` for static analysis of the history, mission, live connection and metrics code. The security workflow also runs CodeQL. For dynamic security checks, the local MCP tests send malformed and out-of-range requests, try invalid save names and verify that stale script edits and writes during an active tool are rejected.

## Reproduce an editing failure

Run `SANITIZE=1 sh tests/properties.sh` to check random navigation graphs, mutation handling, rotated building geometry and document operations. Append a numeric seed to replay one case. Use `sh tests/race.sh` on Linux with Clang for concurrent checkpoints, restore conflicts and shutdown of a live MCP session. Run ThreadSanitizer separately from AddressSanitizer.

Run `python3 tests/classic.py` to check mission staging without starting the game. For an installed campaign, run `python3 tests/studio.py dist/OpenBHD-Editor "$GAME"` to check scoped tool discovery, graph changes, dialogue export and recovery after a missing recording.

## Profile a camera orbit

On Linux, set `OPENBHD_ENGINE` to the engine checkout and `GAME` to the game directory. Run from the editor checkout.

```sh
native="$OPENBHD_ENGINE/native"
work=$(mktemp -d)
g++ -std=c++17 -pg -O2 -Isrc -DOPENBHD_ENGINE -I"$native" \
  tools/orbit.cpp src/view.cpp src/campaign.cpp src/document.cpp \
  "$native/runtime.cpp" "$native/world.cpp" -o "$work/orbit" $(pkg-config --cflags sdl3)
GMON_OUT_PREFIX="$work/profile" "$work/orbit" "$GAME" BH01 90
gprof -b "$work/orbit" "$work"/profile.*
```

The first pass turns the camera half a degree per frame. The second keeps it still to measure redraw cost with a warm cache. Compare median and 95th percentile frame times on the same machine. Peak memory covers the whole process, including campaign import. The disk counter measures blocks written by the process up to each sample.

## Interactive playtest check

Open BH01, move an object without saving and start with F7. Verify the change, then press P and leave the window idle. The clock and frame should stay fixed. F10 should advance the clock by 50 ms. Press F11 and check that the view fills the display when you resume. Switch to another window and return. The test should be paused with the pointer released.

Restart with F6, stop with Shift+F5 and check that the unsaved edit is still present. Repeat from the editor with Shift+F7. After stopping, verify the original window size and position.

Check the renderer next to the FPS counter. Toggle **Clear view** twice while paused. The original image and clock should return unchanged. Mute sound, resume and check for silence. Turn it back on and listen for weapon fire. Set `SDL_AUDIO_DRIVER=disk` and `SDL_AUDIO_DISK_OUTPUT_FILE` to a temporary file to capture the mixer without using speakers.

In **Benchmark**, choose **Mission** to measure the scene and HUD at 640 by 360. Check the backend in the title bar before comparing results. The benchmark uses mission weather, fixed 50 ms steps and no audio. Scene timings include CPU submission and waiting for the final frame. They are not GPU timestamps.

## Release 0.1.0

The [tag workflow](https://github.com/OpenBHD/OpenBHD-Editor/actions/runs/53090073109) built and attested five x64 packages. Anonymous downloads matched both SHA256SUMS and the GitHub asset digests.

| Published package | Check |
| --- | --- |
| Windows installer and ZIP | Installed under Wine on a private desktop. Compared the installed executable with the ZIP, opened a campaign, duplicated a model part and confirmed the unsaved prompt. Uninstall preserved a user file. |
| Linux ZIP | Verified the version and ran the private MCP asset tests with an installed campaign. |
| AppImage | Started with `--appimage-extract-and-run --version`. |
| Flatpak | Imported the bundle into an isolated OSTree repository. |

The tests did not exercise a physical Windows desktop, a mounted AppImage or a full Flatpak desktop session. See [remaining platform checks](../TODO.md#release-checks).
