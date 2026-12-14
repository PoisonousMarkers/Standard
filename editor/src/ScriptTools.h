#pragma once
// Luau script workflow in the editor (ScriptTools.cpp): new scripts from a template,
// opening them in an external text editor, checking them for errors in edit mode,
// the Script component's inspector, and toasts for hot reloads. Internal to the editor.
#include "Editor.h"
#include <string>
#include <vector>

namespace sd::editor {

// The text of a new script called `name` (a table with start / fixedUpdate / update /
// onContact / destroy stubs and a short comment on each).
std::string scriptTemplate(const std::string& name);

// Writes a new script from the template into `folder` (project-relative or absolute;
// "" = the project's scripts/ folder, created if needed) as <name>.luau, made unique.
// Returns the project-relative path, "" on failure (the reason goes to the console).
std::string createScript(Editor& ed, const std::string& folder = {}, const std::string& name = "NewScript");
// createScript in scripts/, then points the Script of every target at it (one undo step).
std::string newScriptFor(Editor& ed, const std::vector<Entity>& targets, const std::string& name);

// Opens a file in the external editor (Preferences > Script editor: "code -g {file}:{line}";
// empty = the system's default app, which can't jump to a line). `path` is project-relative
// or absolute; line 0 = no line. Returns false if the file doesn't exist or nothing could be
// started. The command line that was run is kept for tests (lastExternalCommand).
bool openInExternalEditor(Editor& ed, const std::string& path, int line = 0);
const std::string& lastExternalCommand();
// Tests and headless runs: build the command but don't run it.
void setExternalEditorDryRun(bool dryRun);

// Compiles a script (project-relative path) in a scratch sandbox and runs its top level,
// as the game will when it loads: errors go to the console as "path:line: message" from
// the source "Script". True if it loaded and returned a table.
// `error` gets the first error's text.
bool checkScript(Editor& ed, const std::string& path, std::string* error = nullptr);

// Called every frame: in edit mode, re-checks the scripts used in the scene when their
// files change (with a toast); in Play, turns the engine's hot reload messages into toasts.
void updateScriptTools(Editor& ed);

// The Script component's inspector (a script picker with New / Open, drag and drop from
// the asset browser, the functions the file defines and its status).
void registerScriptInspector();

// Functions a script file's table defines ("start", "update"...), by a quick scan of the
// text ("function Name.start(" / "function Name:start(").
std::vector<std::string> scriptFunctions(const std::string& source);

} // namespace sd::editor
