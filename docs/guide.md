# Mission editor guide

## First mission

Start the editor without a filename to see the welcome window. Choose **Navigate a mission** and press Enter. Each lesson has four steps. Follow the highlighted control, then advance the lesson. **Help** has both **Welcome** and **Tutorials** if you close the window.

1. Choose **File**, then **Campaign**. Select the directory containing your installed game archives.
2. Pick **BH01 Marka Breakdown**. The camera starts at a player spawn.
3. Press **Ctrl+Shift+S**. Give the copy a new name in a writable project folder.
4. Keep the BMS, its `.bms.base` record, the WAC and any `.land` file together. The base record identifies the installed campaign map. The editor remembers the game folder on this computer.

If terrain is missing after moving a project, open that campaign from your installation once, then reopen the copy. A loose BMS without a base record or scene cache opens in object view.

## Inspect and place objects

Press **Ctrl+F** and search for a model, type or serial number. Use **F** to center the selected object. The **Library** tab offers examples already present in the mission. Pick an example, then click the ground to place a copy.

**Ctrl+click** toggles one object in the selection. **Shift+drag** selects visible objects inside a rectangle. Choose **Move**, **Rotate** or **Height** before dragging a selected object. **Ctrl+Shift+V** places the center of a copied group at the camera target and keeps its heights.

In **Info**, choose **Object** for position and assignments. Player starts store stance in the field other units use for team. Use **Behavior** for radius, alert, field of view and player limits. Type a value and press Enter. Tab commits and advances. Esc cancels the field. Check event and script references after deleting objects.

## Arrange the workspace

Drag the divider beside the inspector. Double-click it to reset its width. Choose **Swap Grid and Show** in **View** to reverse those groups. The editor saves the inspector width, group order and snapping preferences locally.

**Split vertically** places a map and perspective camera side by side. **Split horizontally** stacks them. Drag the divider to resize, double-click to center it or choose **Split view** to return to one pane. The two panes share a target.

For a different target choose **Pop out camera** or **Pop out map** under **Camera**. The second window has independent navigation and a shared selection. Use Esc or Ctrl+W in that window to close it. Only one extra scene window can be open.

Use **Ctrl+1** through **Ctrl+3** to bookmark viewpoints and **1** through **3** to recall them in the same mission. In **Help**, choose **Controls** to reassign shortcuts or adjust camera speed. Press Enter to capture a key and Ctrl+Enter to apply.

## Terrain and water

Use the plus and minus controls to adjust the visible grid and snapping interval separately. Select **Raise** or **Lower** under **Terrain**, then click the ground. Use the bracket keys to adjust brush radius. Esc ends sculpting. Water controls change the waterline in half-metre increments.

**Undo terrain** and **Redo terrain** are separate from object history. Check the coastline from above and in perspective before saving. Ripples and lighting are preview effects. The saved terrain records elevation and water level.

## Performance

Choose a renderer in **View**. The status bar shows the active renderer and reports fallback to software. OpenGL needs a 3.3 core context. Vulkan uses SDL GPU. Both return pixels, depth and selection data to the editor. If a graphics driver fails, restart in software mode.

Run **Tools** then **Benchmark** at the same window size and camera position when comparing changes. This measures editor drawing, not game frame rate or mission completion.
