#pragma once
// Remote control for the editor: a localhost socket that takes commands as JSON
// lines, so tools (tools/mcp's MCP server for Claude, scripts, tests) can drive
// a running editor: list and edit entities, change scene and render settings,
// play / stop, take screenshots, read the console.
//
//   request:  {"id": 1, "method": "set_component", "params": {...}}\n
//   response: {"id": 1, "result": {...}}\n   or   {"id": 1, "error": "message"}\n
//
// Commands run on the main thread at the start of the editor's frame, so they
// see and change exactly what the panels do (with undo, dirty flag and all).
// The server only listens on 127.0.0.1. EditorOptions::remotePort picks the port
// (0 turns it off). The command list is in RemoteControl.cpp (kCommands) and
// tools/mcp/README.md.
#include "net/LocalSocket.h"
#include "scene/Reflection.h"
#include <nlohmann/json.hpp>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sd::editor {

class Editor;

inline constexpr int kDefaultRemotePort = 47321;

class RemoteControl {
public:
    RemoteControl(Editor& editor, int port);
    ~RemoteControl();

    bool listening() const { return m_server.valid(); }
    int port() const { return m_port; }

    // Accepts connections, runs every complete request, answers finished waits.
    // Call once per frame from the main thread.
    void poll();

    // Runs one request (for tests): returns the response object.
    Json handle(const Json& request);

private:
    struct Client {
        net::LocalSocket socket;
        std::string buffer;
        bool closed = false;
    };
    // A command that answers on a later frame (screenshots, waiting for frames).
    struct Deferred {
        std::weak_ptr<Client> client;
        Json id;
        // Called each frame; returns true when done and fills result or error.
        std::function<bool(Json& result, std::string& error)> step;
    };
    using Reply = std::function<void(Json result, std::string error)>;

    void run(const std::shared_ptr<Client>& client, const std::string& line);
    void send(Client& client, const Json& id, const Json& result, const std::string& error);

    Editor& m_ed;
    int m_port = 0;
    net::LocalSocket m_server;
    std::vector<std::shared_ptr<Client>> m_clients;
    std::vector<Deferred> m_deferred;
    std::vector<Deferred> m_newDeferred; // added while handling a request
};

// Scripted checks of the commands against an open editor (part of editor --self-test).
// Returns the number of failures; leaves the scene as it found it.
int runRemoteControlChecks(Editor& editor);

} // namespace sd::editor
