# Textures and dialogue

Open **Assets** and choose **Texture editor** or **Sound editor**. Both work on a copy in memory. Press **Esc** to return to the mission. Save each edited file before closing its editor.

## Paint a texture

Open an uncompressed 24-bit or 32-bit BMP or TGA, up to 4096 by 4096 pixels. In **Paint**, choose a swatch or enter six hexadecimal digits. Right-click to sample a pixel. Drag with the left button to paint. Use the wheel to zoom and the middle button to pan.

For a TGA with an alpha channel, **Alpha locked** keeps the existing transparency. **Paint opaque** fills the alpha channel under the brush. Choose **Save a copy** to write a numbered file beside the original. Ctrl+Z and Ctrl+Y undo and redo strokes.

## Generate material maps

The editor estimates height and roughness from the image. A painted shadow can look like a dent. If you have a dedicated height channel, use it instead of luminance.

1. Choose **Normal**. Click **Luminance** to cycle through red, green, blue and any available alpha channel.
2. Set which end of the range represents high ground. Use **Tile edges** for repeating surfaces or **Clamp edges** for individual images. Adjust **Relief** to control the apparent depth.
3. Choose **OpenGL normals** for positive Y or **DirectX normals** for negative Y. This changes the exported green channel.
4. Switch to **Roughness**. Brighter pixels mean a rougher surface. Adjust the base level and contrast. Negative contrast reverses the relationship between height and roughness.
5. In **Lighting**, change the light angle to check the highlights. This preview uses a dielectric material.
6. Choose **Export both maps**. Each export creates a fresh numbered folder beside the source containing 24-bit `normal.tga` and `roughness.tga` at the original resolution.

The maps use the current paint strokes, including unsaved changes. Return to **Paint** and save the base texture separately. Assign the two exported files as linear data in your material tool. Exporting does not change the game archives or assign a new material to a model.

## Prepare a voice line

Save the mission as a BMS file first if you want to add dialogue. The sound editor accepts mono or stereo 16-bit PCM WAV files at 8 to 48 kHz, up to 8 MiB.

1. Drag across the waveform or enter **Start (s)** and **End (s)**. Press Enter to confirm a value. Space starts or stops playback. Enable **Loop** to repeat the selection.
2. Choose **Trim** to keep only the selected range. **Silence** preserves its duration. **Fade in**, **Fade out**, **Reverse**, **Normalize** and gain adjustments affect only the selection. Normalize sets its peak near minus 1 dBFS.
3. For precise volume control, enter a gain from minus 60 to plus 30 dB and click **Apply**. Check the peak before saving. Undo and reduce the gain if the waveform clips.
4. To convert the entire recording, click the rate button until it shows the desired frequency and choose **Resample**. **Mix to mono** combines both channels. Use Ctrl+Z or Ctrl+Y to undo or redo an edit, including a conversion.
5. Choose **Save copy** for a numbered WAV beside the source. For mission dialogue, enter a **Voice** name of up to 48 letters, digits, underscores or hyphens, without the file extension. Choose **Add to mission** to save the full recording under `voices` beside your BMS. Use a new name for each take.
6. Open **Dialogue** for a mission cue or **Cinematics** for a camera shot. Enter the exported filename, including `.wav`, for the shot or mission cue. Choose **Listen** to verify the recording. Save the mission and keep its `voices` folder with it.

See the [editor guide](guide.md) for camera setup and mission testing.
