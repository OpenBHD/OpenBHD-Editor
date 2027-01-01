# Editor backlog

Start with the [current capabilities](STATUS.md) and [test instructions](docs/testing.md). Pick an unchecked item and link its identifier in your issue or pull request. Include a small reproduction, the platform and the result. Keep retail assets and private mission files out of test fixtures.

## Release checks

- [x] Build the native Linux and Windows x64 editor with the same engine revision.
- [x] Run the installed campaign suite, sanitizer checks, concurrent history tests and GPU comparisons.
- [x] Exercise short writes, disk-full failures, failed replacements and retries without filling a disk.
- [x] **R1** Verified [0.1.0](https://github.com/OpenBHD/OpenBHD-Editor/releases/tag/v0.1.0). All five public packages matched SHA256SUMS and the GitHub asset digests. GitHub marked the release immutable.
- [ ] **R2** Test on clean Windows 10 and 11 machines. Install as a standard user, open a campaign from a path with spaces and non-ASCII characters, save a copy, play it, uninstall and confirm that projects survive.
- [ ] **R3** Test the AppImage on a clean desktop with and without FUSE. Install the Flatpak with a read-only game folder and a writable project folder. Confirm the portal can reopen the mission and its companion files after restarting.
- [ ] **R4** Test an upgrade from this release before publishing a patch. Keep themes, keybindings and mission files intact. Use a new patch tag for every published fix.

## Protect project files first

- [ ] **F1** Recover interrupted saves after power loss. Store a small transaction record before replacing the first file. Kill the editor between each replacement and confirm reopening offers a complete old or new set. Keep ambiguous backups for manual recovery.
- [ ] **F2** Detect external changes to open files. Modify a BMS and its WAC in a second process. Offer reload or save a copy before overwriting either file. Cover deleted and renamed files too.
- [ ] **F3** Add crash recovery for unsaved work. Write only after edits and a quiet interval. Cap storage per project, skip unchanged data and clear recovery files after a successful save.
- [ ] **F4** Check missing dependencies before playtest and packaging. List each missing model, texture, voice file and script with its referring object or event. Let users locate a replacement without modifying the original archive.
- [ ] **F5** Test mod packaging on exFAT and network folders. Use a checked copy when hard links are unavailable. Fail safely if the destination appears during export.

## Missions and simulation

- [ ] **M1** Track all 28 campaign missions individually. Record mission code, build, objective sequence, completion state and time of the first divergence from Classic. A loaded map does not count as a completed mission.
- [ ] **M2** Compare vehicle orders in Classic and OpenBHD. Test single actors, groups, loop boundaries, overlapping arrival radii, holds and timed resumes. Check the order fires once and show conflicting scripts in the inspector.
- [ ] **M3** Verify navigation on steep ground, bridges, buildings and shallow water. Compare generated paths with actual patrols. Add fixtures for one-way links, disconnected islands and rotated obstacles.
- [ ] **M4** Compare event traces and WAC commands against the original missions. Flag unsupported actions in the debugger with their event number. Keep unknown records intact on save.
- [ ] **M5** Review every intro and outro with subtitles and audio. Test skipping, missing voice files and transitions back to player control. Add a mute switch before enabling sound in the preview.
- [ ] **M6** Add private multiplayer playtests. Start two to four isolated clients, verify shared objectives and checkpoints, then check reconnect, death and spectator behavior. Stop child processes when the session closes.

## Art and rendering

- [ ] **A1** Save editable material layers and masks. Reopen a 4K project, repaint one channel and compare all six outputs against a clean export. Keep undo memory proportional to touched tiles.
- [ ] **A2** Add per-face materials, UV island selection and overlap warnings. Preserve hard edges and seams through duplication, mirroring and export. Test GLB round trips with two materials and embedded textures.
- [ ] **A3** Add model readiness checks for zero-area triangles, inverted normals, open boundaries, missing UVs, scale and pivot. Select offending faces from the report.
- [ ] **A4** Add collision proxies and levels of detail. Display the active mesh and collision simultaneously. Verify a replacement blocks movement at the expected location before advertising custom collision.
- [ ] **A5** Import a skeleton and skin weights from a redistributable fixture. Verify bind pose, interpolation, loop seams and export before enabling animated GLB output.
- [ ] **A6** Remove synchronous GPU readback from normal viewport drawing. Compare frame times, allocations, picking and screenshots on Vulkan, OpenGL and software. Test driver failure during resize.
- [ ] **A7** Preview animated water, clouds and lighting transitions on the same simulation clock. Compare shoreline depth, fog and shadow direction at several times of day.

## Workspace and automation

- [ ] **W1** Check mixed-DPI monitors at 100%, 150% and 200%. Move all four windows between displays and unplug one. Confirm controls remain visible. Respect compositor placement on Wayland.
- [ ] **W2** Support arbitrary docking and restoring panel arrangements. Provide keyboard access to drag operations, panel focus, reset and closing detached windows.
- [ ] **W3** Audit icon contrast and focus rings in every theme. Give icon-only controls readable names, hover hints and shortcuts. Test minimum window sizes and long filenames.
- [ ] **W4** Add a reusable compound library across projects. Show unresolved object identifiers before placement and store relative references.
- [ ] **W5** Add scoped MCP history inspection and restore-to-copy. Keep mutation unavailable in read-only sessions. Bound result sizes and test stale revisions, missing files and concurrent requests.
- [ ] **W6** Add deterministic image comparisons for the model editor, profiler, palette and route editor. Use generated fixtures for public CI and keep retail captures local unless approved for documentation.
