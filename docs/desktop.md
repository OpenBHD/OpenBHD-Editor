# Desktop packages

Download the package for your system from the [editor builds](https://github.com/OpenBHD/OpenBHD-Editor/actions/workflows/build.yml). Extract the GitHub artifact first. Game files, the OpenBHD client and mission projects are separate.

## Windows x64

Run `OpenBHD-Editor-Setup-x64.exe` for a per-user install and a Start menu shortcut. Use Installed apps to remove it. The installer needs no administrator privileges.

For a portable installation, extract `OpenBHD-Editor-Windows-x64.zip`. Keep the DLL and shaders beside `OpenBHD-Editor.exe` inside the `dist` folder. Settings stay in your user profile.

## Linux x64

**AppImage** bundles SDL3. Use a recent Linux desktop with Fontconfig, FreeType and a system font. The editor is built on Ubuntu 26.04. Older system libraries may be incompatible.

```sh
chmod +x OpenBHD-Editor-x86_64.AppImage
./OpenBHD-Editor-x86_64.AppImage
```

If mounting with FUSE fails, use `./OpenBHD-Editor-x86_64.AppImage --appimage-extract-and-run`.

**Flatpak** uses Freedesktop Platform 26.08 and installs a desktop entry. Install the runtime from your configured Flathub remote if needed.

```sh
flatpak install --user flathub org.freedesktop.Platform//26.08
flatpak install --user ./org.openbhd.Editor.flatpak
flatpak run org.openbhd.Editor
```

The Flatpak has no network or general home directory access. Use the desktop file picker for individual files. A single file grant may prevent saving companion files or opening game archives. To grant access to specific folders, replace the example paths below.

```sh
flatpak override --user --filesystem="/path/to/installed/game:ro" \
  --filesystem="/path/to/mission/projects" org.openbhd.Editor
```

Keep projects outside the game folder. Use the native ZIP or AppImage for playtesting with a host client or using local Git history. The Flatpak cannot invoke host applications directly.

**Portable ZIP** requires SDL3, Fontconfig and FreeType on your system. Extract `OpenBHD-Editor-Linux-x64.zip` and run `OpenBHD-Editor/dist/OpenBHD-Editor`.

The tray menu provides **Show editor**, **Minimize** and **Exit** on supported desktops with SDL 3.4 or newer. Exit uses the same unsaved changes prompt as the window close button. Set `OPENBHD_TRAY=0` to turn off the tray. Some Linux desktops require an indicator extension.

## Optional crash reports

Crash capture is off by default. A build can include an editor-specific public Sentry DSN. To opt in on that build, set `OPENBHD_CRASH_REPORTS=1` before starting the editor. A fatal fault can leave a one-byte category marker for review at the next desktop launch. Very early failures or forced termination may leave no marker.

Choose **Later** to defer, **Discard** to clear the marker or **Send report** to share the displayed category, application, OS, architecture and a random event ID. Sentry receives the network IP. Reports contain no paths, usernames, command lines, logs, screenshots, mission files or memory dumps. Failed sends keep the marker. The Flatpak's default network restrictions prevent submission.

On Linux the marker is `$XDG_STATE_HOME/OpenBHD/editor.fault`, defaulting to `~/.local/state/OpenBHD/editor.fault`. Windows uses `%LOCALAPPDATA%\OpenBHD-editor.fault`. Set `OPENBHD_CRASH_REPORTS=0` to disable capture and review while keeping existing markers.

## Build packages

Use an empty output directory and a release build with both graphics backends. Run the commands from the checkout root on Ubuntu 26.04 after installing the [build dependencies](../README.md).

```sh
sudo apt install desktop-file-utils flatpak ostree squashfs-tools zip unzip file nsis python3
sh tools/package.sh Linux dist packages-linux
```

For Windows, set `SDL3_MINGW` to the SDK directory used for the cross-build. Pass the corresponding output directory as the second argument.

```sh
sh tools/package.sh Windows dist-win packages-windows
```

For static Assimp builds keep `ASSIMP_ROOT` set when packaging so the importer licenses are included. The package script checks the pinned AppImage runtime checksum and verifies ZIP integrity. Linux packaging also exercises AppImage extraction and imports the Flatpak into a temporary repository.

Set `OPENBHD_SENTRY_DSN` at compile time to the public HTTPS DSN of your editor project on Sentry. GitHub builds read the repository variable `OPENBHD_EDITOR_SENTRY_DSN`. Leave it unset to omit reporting. `OPENBHD_REPORTS=0` excludes the reporter even if a DSN is configured. Linux reporting builds need libcurl development headers. Run `sh tools/package-report-test.sh` on Linux to test local consent and marker handling without sending a report.
