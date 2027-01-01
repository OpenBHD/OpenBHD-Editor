# Changelog

## Unreleased

- Play missions with sound, music and Vulkan graphics. Pause audio with the game and toggle sound in the side panel.
- Switch between clear visibility and mission fog without saving a weather change.
- Match the simulation clock to elapsed time and show the active renderer and frame rate.
- Handle friendly casualties and delayed failure dialogue in solo tests.
- Filter model textures and remove the extra layer of haze from the editing view.
- Keep long mission names and status text clear of controls on narrow screens.

## [0.2.0](docs/releases/0.2.0.md)

- Open a BHD installation by selecting or dropping the game folder. Reconnect terrain and models without replacing the objects or waypoints in a loose BMS.
- Create a mission, a map with an optional level building site, or a mod with its own manifest and assets folder.
- Try Vulkan first, then OpenGL and software. Remember the renderer selected in View.
- Fix integer arithmetic in drawing and texture handling, clarify the route loop flag and use thread-safe time conversion in local history.

## [0.1.0](docs/releases/0.1.0.md)

First public preview for Windows and Linux x64.

### Mission editing

- Open installed Black Hawk Down and Team Sabre campaigns. Start a mission on existing terrain and save separate BMS v17 copies.
- Move objects in 3D or on a map. Group buildings into compounds, place objects along paths and inspect density, elevation and slope.
- Sculpt terrain, paint materials, adjust water level and preview weather and time of day.
- Draw numbered routes with direction markers. Assign speed changes, holds and timed stops. Edit AIN navigation nodes, links and zones.
- Edit events, scripts, dialogue, voice clips and opening and closing camera shots.

### Playtesting and review

- Run a silent solo test in the viewport or fullscreen. Pause, step, restart and return to editing.
- Watch actors and objectives, break on events and inspect simulation history.
- Record frame timings for a camera orbit or mission run. Compare baselines and copy measurements as CSV.

### Models and mods

- Import static meshes, including FBX and OBJ. Select connected parts, resize, rotate, duplicate and edit faces.
- Author rigid animation, paint textures and export normal, roughness, metalness, height and packed maps.
- Export static GLB models and package projects with dependency checks. Build models from JSON through the optional local MCP tools.

### Workspace and files

- Choose classic or modern themes, edit shortcuts, search commands and detach the camera, map and inspector.
- Use software, OpenGL or Vulkan rendering. Restore window sizes and layouts on subsequent launches.
- Stage mission files together before replacing originals. Preserve edits after failed imports and offer optional local Git history.

See [current limitations](STATUS.md) and the [editor backlog](TODO.md).
