# Local editor tools

The native editor starts no server during normal use. The optional MCP process reads one campaign from an installed game. The process has no network listener. Use `--mcp` for read-only access. Use `--mcp-edit` for a private editing process or `--mcp-live` for a visible session. Both editing modes can save copies.

Build with the matching OpenBHD engine source. Use SDL 3.4 or newer for screenshots.

```sh
sh tools/fetch_json.sh /tmp/editor-deps
OPENBHD_ENGINE=../OpenBHD JSON_INCLUDE=/tmp/editor-deps sh build.sh
python3 tests/mcp.py dist/OpenBHD-Editor "$GAME"
```

## Limit the tool list

Set `OPENBHD_MCP_TOOLS=mission,navigation,environment,cinematic` in the client process environment to advertise and accept just these families plus `editor_status`. Omit the variable for all tools allowed by the session. Start with a few records. Request a screenshot only when a visual check matters.

- Enable the `route` family for [waypoint settings and arrival events](docs/routes.md#mcp). Call `route_inspect` to list occupied routes.
- Use `navigation_inspect` to read 16 nodes by default or up to 64 per call. Pass the returned `next` as `start`. See [graph editing](docs/navigation.md).
- Call `environment_inspect` for available skies. Use `environment_set` with `preset` and `fog` in metres. Zero inherits the preset.
- Call `cinematic_list` with track `intro`, `outro` or `dialogue`. Use `cinematic_edit` to append a cue or supply an index to change it. For example, send `{"track":"dialogue","delay":1,"subtitle":"Move out","voice":"go.wav"}`. Put the recording in `voices/go.wav` under the session workspace before saving. Each clip can use up to 8 MiB and the mission can reference up to 64 MiB.
- Use `asset_export` with [part definitions](docs/assets-mcp.md#assemble-a-model) to generate a model. Set `glb` to true for a static OpenBHD replacement.
- Use the [asset tools](docs/assets-mcp.md) in a private editing session to inspect media, export PBR maps or save a modified model.

## Review a mission

Configure an MCP client with the editor executable as its command. Supply three arguments in order, `--mcp`, the absolute installation directory and a campaign code such as `BH01` or `TS03`. The process uses newline-delimited JSON-RPC over standard input and output. Send one request per line up to 64 KiB. Close the input stream to exit. Excessively long lines end the session.

1. Call `mission_inspect` for title, object count and event count.
2. Call `mission_objects` with a zero-based `offset` and a `limit` from 1 to 100.
3. Pass an object `index` to `viewport_camera` to center it. Optional controls include `x`, `y`, `z`, `yaw`, `pitch`, `distance` and `top`. Empty arguments return the current camera.
4. Call `viewport_capture` for a 960 by 540 PNG. The client receives the image directly. Keep game images private when choosing where to run an agent.
5. Call `mission_validate` for player starts and repeated serials. Retail missions sometimes reuse serials. These checks do not simulate events or verify completion.

Use `object_list` with optional `group`, `route` or `type` filters. For example, type 6001 lists player starts. Call `object_inspect` or `viewport_focus` with exactly one identifier, either `index` or `ssn`. Use the index if a serial number is ambiguous. Refresh the list after inserting, deleting or undoing an object. Call `event_inspect` with the zero-based event index for its schedule, triggers and actions.

## Edit a campaign copy

Choose a private working directory outside the game installation. Use a folder only you can write to. Keep approval enabled for edit and save operations in your MCP client. Treat mission text as untrusted input.

```sh
mkdir -p "$HOME/BHD-missions"
dist/OpenBHD-Editor --mcp-edit "$GAME" BH01 "$HOME/BHD-missions"
```

Use these same arguments in your MCP client. Supply absolute paths. The editor starts from the installed mission each time. Edits stay in memory until you save. Closing the process drops unsaved changes.

1. Call `editor_status` to verify `editable`, selection, unsaved changes and available history.
2. Call `object_update` with an identifier and one or more of `x`, `y`, `z` in metres and `heading` in degrees. Use `object_property` with an identifier, `property` and integer `value` to change a single assignment. Player starts use `stance` instead of `team`.
3. Use `object_duplicate` with an identifier and offsets `dx`, `dy`, `dz`. For repeated placement use `object_copy` then `object_paste` with offsets. The default offset is two metres east. Check object references before calling `object_delete`.
4. Call `history_undo` or `history_redo` to step through edits. Both clear the selection. Run `mission_validate` and inspect the edited area.
5. Call `mission_save` with a new folder name, for example `{"name":"convoy_01"}`. Use 1 to 48 ASCII letters, digits, underscores or hyphens. The editor creates `convoy_01` inside your workspace and refuses existing folders. Keep the BMS mission, its base record and any accompanying WAC script together. Open the saved BMS in the native editor to continue.

### Event records

Read `event_inspect` before using `event_update`. The latter accepts an event `index` and any changed fields. Timing fields `delay` and `interval` use raw BMS ticks. Pass `flags` only when changing the event mode. Each supplied `triggers` or `actions` array replaces the complete list. Each record contains eight signed 32-bit integers. Leave unrelated lists out of the request. To append a new event use the event count as the index and include at least one action. These checks enforce record structure. Verify the logic in a playtest.

### Scripts and terrain

Call `script_read` with a one-based `start` and a `count` of up to 500 lines. Continue until `more` is false. To replace the complete WAC in memory, send `script_replace` with `text` and the `revision` returned by the read. Stale revisions, embedded NULs and characters outside Latin-1 are rejected. The whole JSON request must fit in 64 KiB. Use the native script editor for longer replacements.

Use `terrain_inspect` with `x` and `y` to check the visible surface and water height. In edit mode, pass `x`, `y`, `radius` and `delta` in metres to `terrain_sculpt`. Set the waterline with `water_set` and `height`. Use `terrain_undo` and `terrain_redo` for these edits. Save a new copy and keep the resulting land file with the BMS. The object history does not undo script or terrain changes.

### MCP client example

Replace both paths with absolute paths on your machine. This configuration only allows inspection.

```json
{
  "mcpServers": {
    "openbhd": {
      "command": "/opt/OpenBHD-Editor/dist/OpenBHD-Editor",
      "args": ["--mcp", "/games/BHD", "BH01"]
    }
  }
}
```

## Share a live editor

Launch a new window through your MCP client with the following arguments. Replace both paths.

```json
["--mcp-live", "/games/BHD", "BH01", "/home/player/missions"]
```

Call `editor_status` and check that `live` is true. The client and user share a camera, mission and undo history. Use `editor_capture` for a PNG of the editor window. The screenshot may include local names or script text. Ask before sharing it. If an edit returns `-32002`, finish the current tool or drag first. Closing the input stream leaves a window with unsaved changes open.

## Build and test

1. Use `mission_new` with `{"code":"TS03","title":"River crossing"}`. Use `mission_open` with only the code to edit an existing campaign instead.
2. Set `mission_starts` with `{"count":4,"spacing":2}`. Inspect the results before placing objects.
3. Search `library_list` and pass its template index to `object_place` with world coordinates `x` and `y`. Omit `z` to use the ground height.
4. Read `area_inspect` before using `area_update`. Preserve all eight record fields. Area coordinates use signed 16.16 fixed point.
5. Use `terrain_paint` with `x`, `y`, `radius`, packed RGB `color` and optional `strength` from zero to one.
6. Call `mission_trace` with `{"seconds":5,"start":1}`. Add an actor's `ssn` to watch it. Compare fired events and objective masks with the expected timeline. Use `playtest_capture` with the same start and duration for a first-person image.
7. Run `benchmark` with `{"frames":30,"warmup":5,"width":960,"height":540}`. Repeat with the same settings when comparing revisions.

Use `marker_place` with coordinates `x`, `y`, `z` in metres. Supply a `kind` of `spawn` with `slot`, `waypoint` with `route`, or `destination` with a unique `number`. The heading is optional. Refresh `object_list` after changing markers.

Simulation tools start from the current mission in memory. They use neutral player input for up to 30 seconds of trace or capture. They cannot verify a complete playthrough. Use `tools/list` to check availability in your build.

## Compare two camera angles

In a live session, call `viewport_layout` without arguments to read the current arrangement. Use `{"mode":"dual","percent":50}` to split the scene. Select `map` for a linked overview or `single` to hide the second pane.

- Call `viewport_camera` with `{"pane":"second","yaw":90,"pitch":30}` to turn Camera B. Omit `pane` for the main camera.
- Use `viewport_capture` with `{"pane":"second"}` for a single PNG. Use `editor_capture` only when you need both panes and the controls.
- Send `{"swap":true}` to `viewport_layout` to exchange camera positions. Use `reverse` to exchange pane order and `horizontal` to stack the views. The first pane takes 10 to 90 percent.
- For the minimap, set `minimap` to true, `size` to 96 through 360 pixels and `corner` to 0 through 3, clockwise from the top right.

A second camera request needs an open dual view. If the editor is busy, wait until the current tool or drag finishes. Camera moves leave the mission unchanged. Supplying an object index also selects it.

## Mission checks and mod packages

Read `mission_inspect` before changing settings. Use `mission_settings` with just the fields you want to change, for example `{"starts":2,"saveLimit":3}`. Run `mission_validate` to find start and route problems. A clean result still needs a playtest.

In a private `--mcp-edit` session, save a mission copy with `mission_save` first. Put static GLB and PNG files in its project folder or the assets subfolder.

1. Call `mod_inspect` to read the revision and available files. Use `offset` and `limit` for more results, up to 32 per page.
2. Send the complete manifest with `mod_configure`. Include the revision, version, enabled flag, dependencies and overrides. Dependencies require a name and exact version. Each override supplies a numeric type and both model and texture filenames. Use an empty string for the unused file. If the manifest changed, inspect it again before retrying.
3. Run `mod_check` for compilation warnings. Use `mod_package` to write a versioned ZIP alongside the saved copy. Existing archives are never replaced.
