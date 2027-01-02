# Mission editor guide

## First mission

Start the editor without a filename to see the welcome window. Choose **Navigate a mission** and press Enter. Each lesson has four steps. Follow the highlighted control, then advance the lesson. **Help** has both **Welcome** and **Tutorials** if you close the window.

1. Choose **File**, then **Campaign**. Select the directory containing your installed game archives.
2. Pick **BH01 Marka Breakdown**. The camera starts at a player spawn.
3. Press **Ctrl+Shift+S**. Give the copy a new name in a writable project folder.
4. Keep the BMS, its `.bms.base` record, the WAC and any `.land` file together. The base record identifies the installed campaign map. The editor remembers the game folder on this computer.

Drop a BMS file into the editor or press **Ctrl+O**. The editor looks up its terrain and models in the installed game. Your file supplies the objects, routes and events. If you see only markers, choose **Select BHD folder** in the viewport and select the folder with `resource.pff` and `localres.pff`. You can also drop that folder into the window. Unmatched custom terrain stays in marker view.

## Recover from a file error

If a mission save fails, keep the editor open. Check the filename in the message. Free disk space, reconnect the drive or close any other program using the file, then retry. Use **Save As** with a new name in a writable folder if needed. Keep a backup of the whole mission folder.

The editor writes temporary files beside the mission before replacing the originals. If a replacement fails, it tries to restore the previous set. If the editor reports an interrupted save, copy the folder including any numbered **.bak** files before retrying. A power loss can interrupt recovery. A separate mod project has its own save.

A damaged **.bms.base** record can prevent a mission from opening. Restore the matching file from a backup. A missing terrain cache may still allow an object view. Reconnect the installed game folder to load the campaign terrain.

## Inspect and place objects

Press **Ctrl+F** and search for a model, type or serial number. Use **F** to center the selected object. The **Library** tab offers examples already present in the mission. Pick an example, then click the ground to place a copy.

**Ctrl+click** toggles one object in the selection. **Shift+drag** selects visible objects inside a rectangle. Choose **Move**, **Rotate** or **Height** before dragging a selected object. **Ctrl+Shift+V** places the center of a copied group at the camera target and keeps its heights.

In **Info**, choose **Object** for position and assignments. Player starts store stance in the field other units use for team. Use **Behavior** for radius, alert, field of view and player limits. Type a value and press Enter. Tab commits and advances. Esc cancels the field. Check event and script references after deleting objects.

## Arrange the workspace

Drag the divider beside the inspector. Double-click it to reset its width. Choose **Swap Grid and Show** in **Window** to reverse those groups. The editor saves the inspector width, group order and snapping preferences locally.

Choose **Customize layout** under **Window**. Drag the title bar aside to see your changes. Use Tab to move between rows and the left and right keys to change a value. Choose preset **1**, **2** or **3**, then **Store** and **Apply**. To restore a preset, select its number, then **Load** and **Apply**. Esc discards the preview and any pending changes to presets.

![Layout settings over two independent views of Marka Breakdown](layout.webp)

**Split vertically** places a map and perspective view side by side. **Split horizontally** stacks them. Drag the divider to resize, double-click to center it or choose **Single view** to close the second pane.

Choose **Dual cameras** to inspect two locations independently. For example, leave one camera above the player start while you check a patrol route in the other. Right-drag to orbit, middle-drag to pan and scroll to zoom in the pane under the pointer. **Swap cameras** exchanges viewpoints. **Reverse panes** moves the views without changing which camera is primary.

Scroll over the minimap to zoom it separately. Click to center the main camera or drag to pan. Adjust the size and corner in **Customize layout**.

Open **Pop out camera**, **Pop out map** and **Pop out tools** together. Close a detached window with Esc or Ctrl+W, or choose **Dock all windows**. Right-click the toolbar to add, remove or reorder commands.

Exit normally to remember open windows, sizes and maximized state. Detached windows return when a mission opens. Windows and X11 try to restore positions on the previous display. If a display is missing, the editor fits the window on an available screen. On Wayland the compositor decides where windows appear.

Press **Ctrl+K** and type part of a command or shortcut. Try “profiler” or “hold”. Press Enter to run a match or Tab to edit its shortcut. Press Enter to record a replacement, Backspace to clear a binding and Ctrl+Enter to apply.

Use **Ctrl+1** through **Ctrl+3** to save the main camera and **1** through **3** to recall it. The editor keeps the last ten saved positions across campaign maps. Copies of the same campaign share three slots. In **Help**, choose **Controls** to reassign shortcuts or adjust camera speed. Press Enter to capture a key and Ctrl+Enter to apply.

## Playtest a mission

Open a campaign or a copy linked to its map. Choose **Mission**, then **General information** to edit the title, environment and player starts. Run **Validate mission** in **Tools** to catch overlapping starts, duplicate serials and missing routes.

Press **F7** for a viewport test or **Shift+F7** for fullscreen. The test takes a snapshot of your current mission, terrain, script and model replacements. It starts at slot one. Choose another available start in the side panel to restart there. Playing leaves your edits intact.

![Testing a mounted gun in Marka Breakdown](playtest.webp)

| Action | Default controls |
| --- | --- |
| Look and move | Click inside the view, then move the mouse and use WASD. Cursor keys also turn the camera. |
| Fire and aim | Left and right mouse buttons |
| Jump, crouch, prone, stand | Space, C, Z, X |
| Lean, reload, night vision | Q and E, R, N |
| Use, mount, board, change view | F, G, B, V |
| Pause or resume | P or Pause. Switching away also pauses. |
| Advance one simulation tick | F10 while paused |
| Restart, toggle fullscreen | F6, F11 |
| Return to editing | Shift+F5. Esc releases a captured pointer and pauses. Press Esc again to stop. |

In the development build, a fatal hit cuts to an outside view before the results screen. Press **Shift+F5** to return to editing at any time. A mission can also fail while you are alive, for example after killing a friendly.

The editor plays weapons, dialogue, water sounds and music from your game folder. Campaign music changes as you enter marked areas and when the mission ends. Click the sound button beside **Clear view** to mute the test. Set `BHD_MUTE=1` before starting the editor to keep playtests silent or `BHD_MUSIC=0` to disable only the soundtrack.

**Clear view** reduces fog so you can inspect distant objects. Click it to restore **Mission fog** and check what players will see. Neither setting changes your mission or enemy vision.

The side panel shows the active renderer and frame rate. Select Vulkan in **View** before starting a test for enhanced materials and shadows. OpenGL editing and machines without Vulkan use software playtests. Tests are solo. Save and use **F5** to launch the separate client.

The 0.2.0 download predates sound and Vulkan playtests.

## Terrain and water

Use the plus and minus controls to adjust the visible grid and snapping interval separately. Select **Raise** or **Lower** under **Scene**, then click the ground. Use the bracket keys to adjust brush radius. Esc ends sculpting. Water controls change the waterline in half-metre increments.

**Undo terrain** and **Redo terrain** are separate from object history. Check the coastline from above and in perspective before saving. Ripples and lighting are preview effects. The terrain file stores elevation, water level and paint layers.

## Performance

**View** opens the renderer choices. **Auto renderer** tries Vulkan first, then OpenGL 3.3, then software. Choose a specific renderer to keep that choice between sessions. The status bar shows which renderer is in use, memory in MiB and FPS during continuous redraws. Two dashes mean the editor is idle.

If a driver prevents startup, launch the AppImage once with `OPENBHD_GPU=0 ./OpenBHD-Editor-x86_64.AppImage`. Choose **Software** in **View** to keep it, or select **Auto renderer** to try the GPU again after updating the driver.

Choose **Tools > Benchmark**. Compare an editor camera orbit or a short simulated mission against a saved baseline. See [frame timings](atlas.md#measure-performance) for the graphs and CSV export.

## Build a mission

In **File**, choose **New mission**, **New map** or **New mod**. Pick the terrain from the installed campaigns or use **Change terrain** to switch. Enter a title of up to 31 Latin-1 characters. Choose **Save as** and enter a new BMS name in a writable project folder.

- **New mission** starts with one grounded player and no other actors, events or script.
- **New map** opens the terrain brush. Keep the original ground or level a 96 m square around the start. The editor saves changes in a `.land` overlay. Classic cannot load the overlay.
- **New mod** opens Mod manager with an `assets` directory and a `.mod.json` manifest. Choose replacements from the base map library.

The original objects remain available in **Library**. Choose **Mission** and set the number of player starts. Check each position for walls, steep ground and water. Extra starts alone do not make a single-player script work in co-op.

Select a group and open **Scene tools**. Adjust its position or heading together. To reuse a building compound, give the selection a name and choose **Store**. Choose **Place** to stamp a copy. Save the mission to keep the library in the companion `.compounds` file.

For a road or fence, pick a piece, set spacing and choose **Draw**. Click the ground at each bend. Backspace removes the last bend. Check the preview before choosing **Place line**. Undo removes the line as a group.

Use the [map editor](atlas.md) to start a mission on the current terrain or check object density. Open [Waypoints](routes.md) to draw a patrol and order a vehicle to stop and resume.

Choose **Place marker** under **Scene**. For a player start, choose an existing slot to move it or the next slot to add a player. For a waypoint, set the route, arrival radius and loop option. For a destination, choose an unused number and enter the effect name if needed. Choose **Pick location** and click the ground. Esc cancels placement.

Open **Areas** to edit the boundaries used by mission triggers. In **Events**, check the area number, conditions and actions. **Ctrl+E** opens the mission script. Save before testing in the client.

## Paint the landscape

Choose **Terrain brush** under **Scene**. Start with a small radius and low strength. Lower hardness to soften the edge. Use a square footprint for foundations. Raise or lower the ground, flatten a building pad to a target elevation, then smooth the approach.

Use **Paint** to tint the ground. Shift-click to sample a color. For a repeating surface, select a texture layer, choose a preset or paste a PNG from the clipboard. Adjust the repeat distance and check the result close up. Changing a layer's tile affects every patch painted with it. Undo terrain reverses a stroke. Keep the `.land` file with the mission.

## Debug an objective

![The BH01 debugger showing a first-person frame, events, objectives and firing history](debugger.webp)

Open **Mission debugger** under **Tools**. Select an event and press F9 to set a breakpoint. Press F10 to advance 50 milliseconds. Use **Resume** to run until a breakpoint or mission end. Enter an actor's serial in **Watch SSN**. When an objective stalls, compare the event conditions with the actor's group, route and current state. Check the timeline for an earlier event that failed to fire.

The debugger runs a separate simulation with no player input. Restart it after editing the mission. Test scripted movement and combat in the client too.

## Plan patrols and visibility

Open [Navigation](navigation.md) to inspect the AIN graph. Select a junction and turn on **Node focus** to follow its links. Use [Graphics and weather](weather.md) to check visibility from the player start. For a local Instant Action test, follow the [Classic export guide](classic.md).

## Edit a mesh

In **Assets**, use **Model viewer** to inspect a selected object. Use **New model** or drop a file or folder into the editor. The [model guide](model.md) covers supported formats, mesh operations and materials. Check the up axis, normals and scale. Use the UV checker before exporting.

Scrub the timeline to frame zero and choose **Set key**. Move to another frame and change position, rotation or scale. Choose linear, smooth or hold interpolation. Set the last frame and playback rate in the [animation editor](model.md). Press Space to play. Export a new OBJ and reopen it to check the result. The editor stores rigid keyframes in OBJ comments. Other applications may ignore or strip them. Skeletal animation and MTL files are unsupported.

See [Textures and dialogue](media.md) for paint controls, PBR maps and voice recording formats.

## Cameras and dialogue

In **Mission**, choose **Cinematics**. Select **Introduction** or **Victory** and add a camera. Move to the next viewpoint, add a second camera and adjust the shot duration. Press Space to preview. Use **Dialogue** for timed or event-driven dialogue. Set the subtitle and voice filename, then choose **Listen** to check the recording. Save the mission to keep the `.cine` file. Copy referenced WAV files with the project.

## Keep local versions

Local history is off by default. Install Git on Linux or Git for Windows to use it. Save the mission, open **File**, choose **Local history** and enable it. Check the assets to include, describe the change and choose **Create checkpoint**. The next checkpoint includes the mission, companion files and only the assets you select. Check your selection again when reopening the panel.

- **Compare with disk** lists changes since the selected checkpoint.
- **Mark baseline** lets you select a second revision for comparison.
- **Restore a copy** creates a folder beside the mission. Open the restored BMS to inspect it. Your working files stay in place.

Closing the panel turns tracking off. Checkpoints are manual. Git reuses identical file contents and stores revisions under the editor's local settings folder. Each mission path has its own history. Moving the mission or saving under a new name starts a separate history. The list shows the latest 100 revisions. Older versions still take space. Keep a backup on another device.

Keep assets beside the mission or one level down in `assets`. Choose up to 64 PNG, BMP, TGA, GLB, OBJ, PLY, STL or WAV files. The limits are 64 MiB per file and 256 MiB per checkpoint. Avoid editing the files in another application while creating a checkpoint.

## Package a mod

Save a mission copy first. Put a static GLB model or a PNG texture beside the BMS or inside its `assets` folder. Open **Mod manager** under **Assets** and click **Refresh**.

1. Select the object type, choose a model or texture and click **Set**. The replacement affects every instance of that type in OpenBHD. The original collision shape stays in use.
2. Add any required projects and check their versions. Click **Check** to review the load order and fix missing files or dependency cycles.
3. Choose **Save project** to write the `.mod.json` file. Press **F7** in the editor to inspect the result. Test close up and at a distance.
4. Save the mission again if you changed it. Choose **Export ZIP** in the manager. Increase the project version for each new archive. Existing files stay intact.

Classic uses a [separate export](classic.md). Its client cannot load OpenBHD model replacements.
