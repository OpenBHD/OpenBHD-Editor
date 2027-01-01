# Classic Instant Action

Save a mission copy in the editor. Use Python 3 to stage loose files for a local test. The destination's parent must exist. The destination itself must be new and outside the game installation.

```sh
python3 tools/classic.py ~/Missions/Draft.bms ~/Missions/NightTest --name nightops
```

On Windows, use `py -3` and quote paths containing spaces.

```powershell
py -3 tools/classic.py "C:\Missions\Draft.bms" "C:\Missions\NightTest" --name nightops
```

The tool creates `nightops.bms` and copies matching WAC and AIN files when present. It preserves the file contents, including the mission title and script references. It skips editor overlays and unrelated files. For compatibility, choose a unique short name starting with a letter, up to eight letters, digits or underscores. Avoid existing mission names.

1. Make a disposable copy of your own game installation.
2. Check that none of the staged names already exist in that copy. Copy the staged files directly beside `dfbhd.exe`. Cancel if asked to replace anything.
3. Start the copy and select the mission in **Instant Action**. Check a visible change such as a different sky. Test scripts, AI routes and objectives separately.
4. Remove only the files you added when finished.

Team Sabre loaded a renamed loose mission and displayed its changed weather in local testing. Script execution, navigation behavior and launch through a mod folder remain unverified. Keep retail-derived missions and test files private.
