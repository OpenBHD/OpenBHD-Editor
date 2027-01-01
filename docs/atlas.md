# Map editor

Open a campaign map or a saved mission copy. Choose **Map editor** in the command palette. To start a mission from scratch, choose **New**, enter a title and press Enter. This keeps the installed terrain and one player start. Save the current mission before creating another.

## Place objects

- **Select** picks a marker. Double-click an object or the ground to return to that location in the scene.
- **Move** lets you drag an object. Its height above ground stays the same. Turn on snapping in the scene before opening the map to use grid coordinates.
- **Stamp** duplicates the selected object at each click.
- Use the type buttons below the selection details to browse objects from the installed campaign. Scroll over the type to browse faster. Click the map to place a copy.
- **Waypoint** appends a point to the current route. Change the route with the plus and minus buttons or the bracket keys. Selecting a waypoint also selects its route.
- Press **Ctrl+Z** to undo or **Ctrl+Y** to redo. Esc returns to the scene. Save a new mission under a new BMS filename.

Pan with the middle button. The wheel zooms at the pointer. Press **F** to fit the mission objects, **M** to show or hide markers and **H** to cycle through layers. Exit the map to use the scene terrain brush and water tools.

## Read a heatmap

![Object density on the mission map](heatmaps.webp)

Choose **Heatmaps** to start with object counts. Choose a cell width of 10, 25 or 50 metres. Counts use fixed world coordinates, so panning and zooming leave the boundaries unchanged. Hover over a cell to read the exact count. The legend gives the highest count across the mission for the selected category. Red marks the busiest cells in that layer.

**Elevation** shows height above the waterline, with the upper color at 120 metres. **Slope** estimates steepness from neighbouring ground samples one metre apart. The upper color starts at 45 degrees. Check steep ground in 3D before placing starts. Object density alone cannot predict frame time or AI behaviour.

## Measure performance

![Scene timings for a 72-frame mission run](profiler.webp)

Choose **Benchmark**. **Editor orbit** times one full turn using the selected viewport renderer. **Mission** runs a separate native simulation from the first player start on an installed map. It includes current mission edits, WAC, terrain and model replacements. The first image warms up the renderer before timing starts. Each sampled step advances the simulation by 50 milliseconds with neutral input. Both modes use 640 by 360 pixels and record up to 72 frames. They exclude audio and window presentation.

Click the FPS button to switch budgets. The chart shows elapsed time per frame and a horizontal budget line. Compare the number of late frames and the longest consecutive run. Click a bar to inspect its timing or use the left and right keys. **Slowest** returns to the largest measured frame. The preview always shows the latest image.

In mission mode, **Scene passes** breaks down drawing time. Finish includes foreground work and the remaining draw time. **Frame stages** returns to simulation, scene and HUD timings. **Set baseline** pins the current mean for comparison with another run of the same mode. Changing modes or closing the benchmark clears the baseline.

Press Space to pause, **R** to repeat or Esc to close. **Copy CSV** puts the frame timings on the clipboard. Compare runs on the same machine with the same camera and renderer.
