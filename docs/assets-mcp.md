# Private asset tools

Use an editor build with MCP and engine support. Asset tools run only in a private `--mcp-edit` process. They do not change the active mission. The read-only and live editor modes omit them.

## Prepare the workspace

Choose a private folder outside the game. On Linux, only your account should have write access. Create a subfolder named `inputs` and copy the models, textures or voice files you want to work with into it. Keep both folders private for the entire session. Use trusted assets and avoid concurrent file changes.

```sh
mkdir -m 700 "$HOME/BHD-art"
mkdir -m 700 "$HOME/BHD-art/inputs"
OPENBHD_MCP_TOOLS=asset dist/OpenBHD-Editor --mcp-edit "$GAME" BH01 "$HOME/BHD-art"
```

Use the same arguments in your MCP client. On Windows, specify the path to OpenBHD-Editor.exe, the game folder and the workspace. The optional environment variable limits discovery to the asset tools and editor status.

Names use 1 to 48 ASCII letters, digits, underscores or hyphens. For an input file, include its extension. For a previous export, pass just the folder name. Paths, symbolic links, hard links and Windows device names are rejected.

## Inspect and preview

Call `asset_inspect` with `{"source":"tower.obj","face":0,"frame":10}` to inspect one triangle and the interpolated pose. Both indices are optional. The response includes triangle count, UV availability, bounds, material and 16 rigid keys by default. Pass the returned `next` as `offset` and use `limit` up to 64. Pose values are X, Y, Z in metres, yaw in degrees and uniform scale. FBX import requires an Assimp build and reads static geometry.

Call `asset_capture` with `{"source":"tower.obj"}` for a PNG of the model viewer. This tool also previews BMP and TGA textures and displays the waveform of a 16-bit PCM WAV without playing it. It requires SDL 3.4 or newer.

## Assemble a model

Pass a list of parts to `asset_export`. This example builds a flanged pipe with eight bolt heads. Save the JSON in your own project to adjust dimensions and generate another version with a fresh name.

```json
{
  "name": "pipe01",
  "glb": true,
  "material": [0.3, 0.32, 0.34, 0.44, 0.85],
  "parts": [
    {
      "shape": "lathe",
      "segments": 32,
      "size": [0.4, 0.4, 1],
      "position": [0, 0, 0.5],
      "profile": [[0.45, 0], [0.6, 0], [0.6, 0.9], [1, 0.9], [1, 1], [0.45, 1], [0.45, 0]],
      "uv": [0, 0, 0.75, 1]
    },
    {
      "shape": "cylinder",
      "segments": 6,
      "size": [0.03, 0.03, 0.012],
      "position": [0.16, 0, 1.006],
      "count": 8,
      "orbit": 45,
      "uv": [0.75, 0, 1, 1]
    }
  ]
}
```

- Choose `box`, `plane`, `sphere`, `cylinder`, `cone` or `lathe`. Each starts centered at the origin with one metre dimensions. Z points up. A plane lies in XY.
- Set XYZ `size` in metres, then XYZ `rotation` in degrees, then XYZ `position` in metres. Dimensions range from 0.001 to 10,000 metres.
- Use `segments` from 3 to 96 for cylinders, cones and lathes. The default is 24. For a lathe, supply 2 to 64 `profile` pairs of radius and height from 0 to 1. Radius 1 reaches the outer edge. Height 0 is the bottom. Trace the outside upward and the inside downward. Repeat the first pair to close a hollow profile.
- Set `count` for up to 256 copies. Each successive copy turns by `orbit` degrees around world Z, then advances by the XYZ `step` vector in world metres. Use both for a spiral.
- Assign a texture rectangle with `uv` as minimum U, minimum V, maximum U and maximum V in the unit square. Faces and copies may share UVs. Check seams and overlaps before baking a unique lightmap.
- Keep each request within 256 part definitions, 4,096 instances and 100,000 triangles. The editor reads back the OBJ and reports counts and bounds. Check the result with `asset_capture` and `asset_inspect`.

Set `glb` to true for a static model. The result includes paths to `model.obj` and `model.glb` in the new folder. Use OBJ for further edits. For GLB, omit animation keys and keep coordinates within 2,048 metres of the origin on each axis. The [mod manager](guide.md) accepts the GLB file. Rename it to a unique asset name before combining several models in a project.

Try the [water tower recipe](../examples/water-tower.json). Pass its JSON object as the arguments to `asset_export`. Expect 75 instances and 4,068 triangles. Call `asset_capture` with `{"source":"water_tower"}` to check the legs, ladder and railings. Change the name before exporting a variation.

![Water tower built from 15 part definitions in the native model editor](water-tower.webp)

This recipe creates one rigid mesh with one material. Parts remain separate triangle surfaces. Check intersections, collision, levels of detail and the target game format separately. The tool accepts structured data only and runs no scripts.

## Build and export

Call `asset_export` with a new folder name. Provide exactly one of `source`, `primitive` or `parts`. Available primitives are cube, plane, cylinder and sphere. This example creates a panel that turns 90 degrees over two seconds.

```json
{
  "name": "gate01",
  "primitive": "plane",
  "material": [0.21, 0.27, 0.19, 0.65, 0.1],
  "keys": [
    {"frame": 0},
    {"frame": 40, "yaw": 90}
  ]
}
```

The editor writes `gate01/model.obj` in the workspace. Inspect the result with `{"source":"gate01"}`. To create another version, call `asset_export` with `{"name":"gate02","source":"gate01","operation":"subdivide","face":0}`. Existing folders are never reused.

- Each request can reverse, erase, subdivide or extrude one triangle. Inspect the new face numbering before the next edit.
- Optional transforms include `center`, `mirror`, `swapYZ`, `flip` and `scale`.
- Material values are linear red, green, blue, roughness and metalness from zero to one.
- Defaults are `end` 200 and `fps` 20. Set `end` from 1 to 3600 and `fps` from 1 to 60. Keys accept `rotateX`, `rotateY`, `yaw` in degrees and a `curve` of `linear`, `smooth` or `hold`. The sampled X and Y rotations appear beside the original five-value pose. Supplying `keys` replaces the entire track. An empty list removes it.
- OBJ comments carry OpenBHD materials and rigid keys. Other programs may drop them. Export does not install models in the game.

## Generate PBR maps

Call `asset_material` with `{"source":"metal.tga","name":"sheet","metalness":95,"roughness":30,"relief":3}`. A new folder contains [six TGA maps](media.md#generate-material-maps). Use `heightSource` 0 for luminance, 1 through 3 for RGB or 4 for alpha. Set `metalMask` to 0 for uniform metalness, 1 for height or 2 for inverse height. Optional flags are `directX`, `tile` and `invert`. The contrast range is minus 100 to 100.

## Test

Run `python3 tests/assets_mcp.py dist/OpenBHD-Editor "$GAME"` against an engine build. For Assimp builds, append a path to a small local FBX fixture. The test creates its own temporary workspace and checks path restrictions, overwrite protection, face changes, key interpolation and preview images.
