# Contributing

Pick a missing control or workflow in [Port status](STATUS.md). Include a reproducible test, the platform and the mission code. Run `sh test.sh` before opening a pull request. Keep retail assets, extracted maps, private settings and compiled binaries outside Git.

## Renderer checks

With SDL3, glslang, Vulkan and OpenGL installed, run `sh tests/gpu.sh` for offscreen comparisons. To repeat the comparisons with a local installation run

```sh
OPENBHD_ENGINE=../OpenBHD sh tests/gpu.sh "$GAME"
```

Append mission IDs after the installation folder to limit the run. Each backend renders the same camera in perspective, map and two split layouts. The test compares color channels and picking IDs against software rendering. A mean absolute channel difference above 2 on the 8-bit scale or more than 1% different pick IDs fails the check. These tolerances allow for edge rasterization. Review captures when changing shaders, even if the comparisons pass.

The timing lines include device startup. Use the in-editor benchmark for repeated frames. Use [MCP setup](MCP.md) to test mission edits and screenshots separately.
