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
sh build.sh
python3 tests/mcp.py dist/OpenBHD-Editor "$GAME"
python3 tests/live.py dist/OpenBHD-Editor "$GAME"
```

The local run adds campaign import, scene picking, simulated events and live MCP requests. It checks successful edits and rejected requests in temporary workspaces. Run the live test with `--isolated-x11` only on a private X display with xdotool installed. It sends keyboard input.

Report the editor revision, platform, driver, campaign code and steps to reproduce. Remove personal paths from logs. Keep game archives, missions and save files out of public reports.

## Coverage baseline

| Linux software suite | Lines | Functions | Branches |
| --- | ---: | ---: | ---: |
| Installed campaigns and synthetic projects | 87.57% | 90.76% | 69.05% |
| Synthetic projects only | 71.66% | 75.99% | 57.47% |

The installed campaign run enforces 85% line coverage for the instrumented editor source. The public workflow runs without game data. These numbers exclude graphics drivers, the separate GPU builds, test code, the campaign export helper and the OpenBHD engine. They measure code execution, not mission completion.

Run `sh tools/lint.sh` for static analysis of the history, mission, live connection and metrics code. The security workflow also runs CodeQL. For dynamic security checks, the local MCP tests send malformed and out-of-range requests, try invalid save names and verify that stale script edits and writes during an active tool are rejected.
