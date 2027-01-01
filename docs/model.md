# Model editor

Choose **New model** to start with a one metre cube. Use **Import model** or drop a model file into the main window to edit existing work. The mission stays open. **Model viewer** lets you inspect selected campaign objects separately.

## Import

All builds read Wavefront OBJ. Builds with Assimp also read FBX, glTF 2.0, GLB 2.0, Collada DAE, 3DS, PLY and STL. Use uncompressed geometry and keep models under 64 MiB and 100,000 triangles. Use only trusted files.

Drop a folder to open its first model in filename order. Press **Page Up** or **Page Down** to browse other models. Export edits before changing files. The editor skips links and subfolders and accepts folders with up to 4,096 entries.

The importer flattens scene transforms into one mesh and uses the first material's color, roughness and metalness when available. For glTF, embed geometry or keep binary buffers in plain `.bin` files beside the model. The editor ignores external material libraries, texture references, skeletons and source animations.

## Inspect and edit

Drag the viewport to orbit. Turn the wheel to zoom. Press **R** to return to the default view.

| Key | View |
| --- | --- |
| W | Triangle edges |
| I | Surface normals |
| T | UV checker |
| U | Unlit colors |

Use **Y up to Z up** for a model lying on its side. **Recenter** puts the center of the bounding box at the origin. Use **Half** and **Double** to adjust model size.

In **Mesh**, add a cube, plane, cylinder or sphere beside the model along its local X axis. Choose **Face** and click a triangle to select it. **Extrude** raises the triangle and fills the sides. **Subdivide** splits it into four faces. **Reverse** changes its winding and normals. **Delete** removes just that triangle and can leave a hole. Use **Ctrl+Z** and **Ctrl+Y** to undo and redo.

## Build with parts

Double-click a triangle or choose **Mesh > Part** and click a surface. The highlight follows triangles that share complete edges, even across UV seams. Parts that share an edge can become a single selection. Check the highlight before deleting. Adding a shape selects the new part.

1. Click an X, Y or Z field below the viewport. Type a number and press Enter. Esc cancels.
2. **Centre** places the middle of the bounding box in metres. **Size** sets its width, depth or height about that centre. A flat plane needs thickness before you can resize its flat axis.
3. **Turn** rotates the part by the number of degrees you enter and returns to zero. Dimensions update after rotation. These controls use local axes before whole-model scale, mirroring and animation.
4. Press **Ctrl+D** to duplicate the selection along X. The copy stays selected. **Delete** removes the highlighted part. The mesh must retain at least one triangle.

For a simple fence, resize the starting cube to 0.1 by 0.1 by 1.2 metres. Duplicate it and set the copy’s X centre to 2. Add a cube for a rail, set its size to 2 by 0.05 by 0.12 metres and place its centre at X 1, Y 0, Z 0.4.

## Materials

Choose **Material** and start with a preset. Click a value, type a percentage and press Enter to adjust the linear red, green, blue, roughness and metalness values. The viewport uses a directional light and a GGX specular highlight.

Drop uncompressed 24 or 32 bit TGA images up to 4096 by 4096 onto a model with UVs. Names containing `normal`, `rough` or `metal` select the corresponding map. Other names set base color. Each map overrides the matching material channels until you click **Clear preview maps**. Use OpenGL tangent-space normals. The [texture editor](media.md) can generate a complete map set. Drop albedo, normal, roughness and metalness separately for this preview.

## Animation and export

Choose **Animation editor** in **Assets** for a cube with a starting key. To use your own mesh, open it and choose **Animate**. The timeline moves the whole mesh. You can store up to 2,048 keys.

### Make a turntable

1. Press Home, then K. Click the **End** value below the model, type **60** and press Enter. Set the frame rate to **30** the same way.
2. Press End. Click the **Yaw** value, type **360** and press Enter. The editor adds a key at frame 60. Use **Rot X** or **Rot Y** to tilt the model.
3. Press Home and click **Linear** to switch to **Smooth**. Press Space to play. The two-second turn accelerates at the beginning and slows near the end.
4. Click the curve again for **Hold**. This keeps the first pose until the next key. The curve on each key controls the interval after it.

Drag the ruler to scrub. Use Left and Right to step. Press Insert or K to add a key, Delete to remove it or Ctrl+Left and Ctrl+Right to move it one frame. Moving never overwrites another key. Ctrl+C samples a pose, even between keys. Ctrl+V inserts or replaces the key under the playhead. Undo and redo also cover changes to timing.

Set an end frame from 1 to 3,600 and a rate from 1 to 60 frames per second. The preview samples the clip on the editor's 20 Hz clock. Rates above 20 skip displayed frames during playback. Step through individual frames to inspect them. Position uses metres. Rotation applies around X, Y and then Z in degrees. Scale is uniform.

Press **Ctrl+S** to export an OBJ. Transforms are baked into the geometry. OpenBHD stores numeric material values and rigid animation keys in OBJ comments. Other applications may strip those comments. Keep the original image files separately. Preview maps are temporary. Export leaves campaign assets and archives untouched.

## Use a model in OpenBHD

In builds with the JSON tools enabled, press **Ctrl+S** and save a static model with a **.glb** extension in the mission’s **assets** folder. Choose **Mod manager**, click **Refresh** and assign it to a world object. Check its scale, pivot and orientation in a playtest. Collision stays with the original object.

The GLB contains one mesh, normals, material values and UVs when all corners have them. Preview images stay separate. Use OBJ for animated work. GLB export rejects animation keys. OpenBHD uses Z up in the editor and converts to Y up in glTF files.

You can also [build a model from a list of parts](assets-mcp.md#assemble-a-model). The water tower example uses a lathe for the tank and repeated shapes for the frame, ladder and railings.

## Build additional importers

Linux builds discover a system Assimp installation using pkg-config. To use the pinned static build, install CMake, Ninja, curl and a C++ compiler and run these commands from the repository root.

```sh
sh tools/build_assimp.sh /tmp/openbhd-assimp
ASSIMP_ROOT=/tmp/openbhd-assimp sh build.sh
```

For a MinGW cross-build, pass `windows` as the second argument to the dependency script and set `ASSIMP_ROOT` to that Windows installation. Include the generated license files when distributing static builds.
