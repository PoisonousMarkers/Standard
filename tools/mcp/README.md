# standard_mcp: Claude in the editor

`standard_mcp` is an [MCP](https://modelcontextprotocol.io) server that lets Claude
(Claude Code or Claude Desktop) drive the Standard editor: look at and edit the open
scene, spawn models, change the environment and render settings, play and stop,
poke the game's flags, read the console, take screenshots, build and run the tests.

```
Claude ──stdio (MCP)── standard_mcp ──127.0.0.1:47321 (JSON lines)── editor
```

The editor listens on 127.0.0.1:47321 whenever it runs (`--remote-port N` picks
another port, `--no-remote` turns it off). A game's own editor (an app that links
`Standard::Editor` and the game, such as `relief_editor`) listens the same way; start it
with `editor_launch` `app: "relief_editor"` so Play runs the real game. One editor runs
at a time per port. `standard_mcp` is started by Claude, and
forwards editor tools to it. It can also start the editor itself (`editor_launch`).

## Install (Windows)

In a Developer PowerShell for VS 2026, in the repository folder (after `cmake --preset windows`):

```powershell
powershell -ExecutionPolicy Bypass -File tools\mcp\install.ps1
```

It builds `standard_mcp`, the editor, the unit tests and any game's own editor, copies `standard_mcp.exe` to
`%LOCALAPPDATA%\StandardMCP` (`-Destination DIR` for another folder) and registers it
with Claude Code for every folder (`claude mcp add --scope user standard-editor`).
Add `-Desktop` to also add it to Claude Desktop's `claude_desktop_config.json`
(restart Claude Desktop after). The copy keeps a rebuild of the engine from failing
because Claude has the server open; run the script again after changing `tools/mcp`.

The copy remembers this checkout, its build folder and the configuration it was built
in, so `build`, `run_tests` and `editor_launch` work from anywhere. Override with
`--repo DIR --build-dir DIR --config CFG --editor PATH --port N`.

By hand, for Claude Code:

```powershell
claude mcp add --scope user standard-editor -- "C:\path\to\standard_mcp.exe"
```

and for Claude Desktop (`%APPDATA%\Claude\claude_desktop_config.json`):

```json
{ "mcpServers": { "standard-editor": { "command": "C:\\path\\to\\standard_mcp.exe" } } }
```

Linux: `cmake --build --preset ninja-debug --target standard_mcp editor`, then
`claude mcp add --scope user standard-editor -- $PWD/build/debug/bin/standard_mcp`.

## Tools

| Area | Tools |
|---|---|
| Editor process | `editor_status`, `editor_launch`, `quit_editor` |
| Entities | `list_entities`, `get_entity`, `create_entity`, `spawn_model`, `set_component`, `set_transform`, `remove_component`, `rename_entity`, `delete_entity`, `duplicate_entity`, `reparent_entity`, `select_entity`, `focus_entity` |
| Reference | `list_component_types`, `describe_settings`, `list_meshes`, `list_assets` |
| Scene | `get_scene_settings`, `set_scene_settings`, `save_scene`, `open_scene`, `new_scene`, `undo`, `redo` |
| Rendering | `get_render_settings`, `set_render_settings`, `get_view_camera`, `set_view_camera`, `screenshot` |
| Play | `play`, `pause`, `step`, `stop`, `wait`, `get_game_state`, `set_game_state` |
| Game data | `get_game_data`, `set_game_data` |
| Code | `build`, `run_tests`, `get_log` |

Entities are named by id or by name. Edits go through the editor's own commands, so
they are undoable (Ctrl+Z works too), mark the scene unsaved and show up in the panels
straight away; nothing is written to disk until `save_scene`. `open_scene`,
`new_scene` and `quit_editor` refuse to throw away unsaved changes unless asked to.
Screenshots come back to Claude as images (scaled to 1280 wide); the full-size PNG
stays in the temp folder or `saveTo`.

On Windows the editor can't be rebuilt while it runs: `quit_editor`, `build`, `editor_launch`.

## Protocol (for other tools)

One JSON object per line each way: `{"id": 1, "method": "get_entity", "params": {"entity": "Player"}}`
answered by `{"id": 1, "result": {...}}` or `{"id": 1, "error": "..."}`. The methods are
the editor tools above (see `editor/src/RemoteControl.cpp`); `list_commands` lists them.
`tools/mcp/Tools.inc` holds the MCP tool descriptions; `editor --self-test` checks that
every editor tool there has a command.
