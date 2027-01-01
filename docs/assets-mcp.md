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

## Build and export

Call `asset_export` with a new folder name. Choose either a source or a primitive. Available primitives are cube, plane, cylinder and sphere. This example creates a panel that turns 90 degrees over two seconds.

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
