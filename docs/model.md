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

In **Mesh**, add a cube, plane, cylinder or sphere beside the model along its local X axis. Click a triangle to select it. **Extrude** raises the triangle and fills the sides. **Subdivide** splits it into four faces. **Reverse** changes its winding and normals. **Delete** removes just that triangle and can leave a hole. Use **Ctrl+Z** and **Ctrl+Y** to undo and redo.

## Materials

Choose **Material** and start with a preset or adjust the linear red, green, blue, roughness and metalness values. The viewport uses a directional light and a GGX specular highlight.

Drop uncompressed 24 or 32 bit TGA images up to 4096 by 4096 onto a model with UVs. Names containing `normal`, `rough` or `metal` select the corresponding map. Other names set base color. Each map overrides the matching material channels until you click **Clear preview maps**. Use OpenGL tangent-space normals. The [texture editor](media.md) can generate normal and roughness maps.

## Animation and export

In **Animate**, drag the timeline, then adjust east, north, height, yaw or scale to set a key automatically. Press **K** to hold the current pose at a frame. Use the left and right arrow keys to step, **Space** to play and **Delete** to remove a key in this tab. The whole mesh moves together over ten seconds at 20 frames per second.

Press **Ctrl+S** to export an OBJ. Transforms are baked into the geometry. OpenBHD stores numeric material values and rigid animation keys in OBJ comments. Other applications may strip those comments. Keep the original image files separately. Preview maps are temporary. Export leaves campaign assets and archives untouched.

## Build additional importers

Linux builds discover a system Assimp installation using pkg-config. To use the pinned static build, install CMake, Ninja, curl and a C++ compiler and run these commands from the repository root.

```sh
sh tools/build_assimp.sh /tmp/openbhd-assimp
ASSIMP_ROOT=/tmp/openbhd-assimp sh build.sh
```

For a MinGW cross-build, pass `windows` as the second argument to the dependency script and set `ASSIMP_ROOT` to that Windows installation. Include the generated license files when distributing static builds.
