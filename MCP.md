# Local editor tools

The native editor starts no server during normal use. The optional MCP process reads one campaign from an installed game. Its camera is independent of any running editor. There are no file writes or network listeners.

Build with the matching OpenBHD engine source. Use SDL 3.4 or newer for screenshots.

```sh
sh tools/fetch_json.sh /tmp/editor-deps
OPENBHD_ENGINE=../OpenBHD JSON_INCLUDE=/tmp/editor-deps sh build.sh
python3 tests/mcp.py dist/OpenBHD-Editor "$GAME"
```

Configure an MCP client with the editor executable as its command. Supply three arguments in order, `--mcp`, the absolute installation directory and a campaign code such as `BH01` or `TS03`. The process uses newline-delimited JSON-RPC over standard input and output. Send one request per line up to 64 KiB. Close the input stream to exit. Excessively long lines end the session.

1. Call `mission_inspect` for title, object count and event count.
2. Call `mission_objects` with a zero-based `offset` and a `limit` from 1 to 100.
3. Pass an object `index` to `viewport_camera` to center it. Optional controls include `yaw`, `pitch`, `distance` and `top`. Empty arguments return the current camera.
4. Call `viewport_capture` for a 960 by 540 PNG. The client receives the image directly. Keep game images private when choosing where to run an agent.
5. Call `mission_validate` for player starts and repeated serials. Retail missions sometimes reuse serials. These checks do not simulate events or verify completion.
