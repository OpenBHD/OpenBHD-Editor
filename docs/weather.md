# Mission weather

Open a mission, then choose **Tools** and **Graphics and weather**. Select a numbered sky in the Dawn, Day, Dusk or Night row. The small horizon preview stays visible even when the camera points down at the terrain.

**Preview** switches the 3D view between the original editor lighting and the selected environment. Move the camera to check distant landmarks and visibility from the player start. Split and detached cameras follow the same weather. Top views and the minimap keep their map colors.

![The sky selector and fog controls over Marka Breakdown](weather.webp)

## Fog distance

Click the number and type a distance in metres. The plus and minus buttons and mouse wheel change it by ten metres. The up and down keys change it by one. Choose **Inherit** to use the sky preset's own visibility. The mission value is then zero.

**Apply** or Enter updates the mission. Undo restores both the previous environment and fog distance in one step. Escape, the close button and **Cancel** discard pending edits. Save your mission copy to keep the change.

## What the preview shows

An engine build reads all 20 stock environment presets and their cloud layers from the installed game's resource.pff. It displays a still sky with the initial lighting and distance fog. The preview leaves editor markers visible. A mission script can change these settings during play. Use a playtest to check scripted transitions.

Without the game archive or engine integration, the panel still edits the mission fields. Unknown custom environments are left alone unless you choose and apply a stock sky. No preset or texture is written back to the game archives.
