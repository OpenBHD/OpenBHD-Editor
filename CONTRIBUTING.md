# Contributing

## Pick an issue

Check [open issues](https://github.com/OpenBHD/OpenBHD-Editor/issues) and [pull requests](https://github.com/OpenBHD/OpenBHD-Editor/pulls) for related work. Comment on the issue before starting so others can coordinate. If nothing matches, [open a report](https://github.com/OpenBHD/OpenBHD-Editor/issues/new/choose). Report security problems privately through [security advisories](https://github.com/OpenBHD/OpenBHD-Editor/security/advisories/new).

## Submit a change

1. Create a branch from the latest `master` in your fork. Include the issue number in the branch name.
2. Keep the change focused. Record the mission or generated fixture, operating system, renderer and display scale where relevant.
3. Open a pull request against `master`. Include the checks you ran and anything you could not verify. Use `Closes #123` for a complete fix or `Refs #123` for partial progress. Replace 123 with the issue number.

## Project checks

Pick a missing control or workflow in [Port status](STATUS.md). Include a reproducible test, the platform and the mission code. Run `sh test.sh` before opening a pull request. Keep retail assets, extracted maps, private settings and compiled binaries outside Git.

## Renderer checks

With SDL3, glslang, Vulkan and OpenGL installed, run `sh tests/gpu.sh` for offscreen comparisons. To repeat the comparisons with a local installation run

```sh
OPENBHD_ENGINE=../OpenBHD sh tests/gpu.sh "$GAME"
```

Append mission IDs after the installation folder to limit the run. Each backend renders the same camera in perspective, map and two split layouts. The test compares color channels and picking IDs against software rendering. A mean absolute channel difference above 2 on the 8-bit scale or more than 1% different pick IDs fails the check. These tolerances allow for edge rasterization. Review captures when changing shaders, even if the comparisons pass.

The timing lines include device startup. Use the in-editor benchmark for repeated frames. Use [MCP setup](MCP.md) to test mission edits and screenshots separately.

## Workflow dependencies

Run `renovate-config-validator --strict renovate.json` after changing the update policy. Use `renovate --platform=local --dry-run=lookup` for a read-only check from the repository root. GitHub lookups may require a read-only token. Keep actions pinned to full commit hashes and check upstream changes before merging. The configuration limits Renovate to GitHub Actions and disables automatic merging.
