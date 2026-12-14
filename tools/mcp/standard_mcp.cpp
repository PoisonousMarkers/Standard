// standard_mcp: an MCP server (Model Context Protocol, stdio transport) that lets
// Claude drive the Standard editor. Claude Code / Claude Desktop start it; it
// talks JSON-RPC on stdin / stdout and forwards editor tools to the running
// editor's remote control on 127.0.0.1 (editor/src/RemoteControl.h). It can
// also start the editor, build with CMake and run the tests.
//
//   standard_mcp [--port 47321] [--repo DIR] [--build-dir DIR] [--config Debug] [--editor PATH]
//
// Defaults come from the build that produced it (this checkout and build folder).
// See tools/mcp/README.md for registering it with Claude.
#include "net/LocalSocket.h"

#include <nlohmann/json.hpp>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#define popen _popen
#define pclose _pclose
#else
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#ifndef SD_MCP_REPO_DIR
#define SD_MCP_REPO_DIR ""
#endif
#ifndef SD_MCP_BUILD_DIR
#define SD_MCP_BUILD_DIR ""
#endif
#ifndef SD_MCP_CONFIG
#define SD_MCP_CONFIG ""
#endif
#ifndef SD_MCP_CMAKE
#define SD_MCP_CMAKE "cmake"
#endif
#ifndef SD_MCP_CTEST
#define SD_MCP_CTEST "ctest"
#endif
#ifndef SD_MCP_EDITOR_PATH
#define SD_MCP_EDITOR_PATH ""
#endif

namespace fs = std::filesystem;
using Json = nlohmann::json;
using sd::net::LocalSocket;

namespace {

constexpr const char* kServerVersion = "0.1.0";
constexpr const char* kToolsJson =
#include "Tools.inc"
    ;

struct Config {
    int port = 47321;
    std::string repo = SD_MCP_REPO_DIR;
    std::string buildDir = SD_MCP_BUILD_DIR;
    std::string config = SD_MCP_CONFIG;
    std::string editor = SD_MCP_EDITOR_PATH;
} g_cfg;

void logErr(const std::string& s) { std::cerr << "[standard_mcp] " << s << std::endl; }

// --- Talking to the editor -----------------------------------------------------------

LocalSocket g_editor;
int g_nextId = 1;

// Sends one request to the editor; reconnects once if the connection dropped.
bool editorCall(const std::string& method, const Json& params, Json& result, std::string& error, int timeoutMs = 30000) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (!g_editor) {
            std::string why;
            g_editor = LocalSocket::connect(static_cast<uint16_t>(g_cfg.port), 1500, &why);
            if (!g_editor) {
                error = "The Standard editor isn't running (nothing answers on 127.0.0.1:" + std::to_string(g_cfg.port) +
                        "). Call editor_launch to start it.";
                return false;
            }
        }
        int id = g_nextId++;
        Json req{{"id", id}, {"method", method}, {"params", params.is_null() ? Json::object() : params}};
        if (!g_editor.sendAll(req.dump() + "\n")) {
            g_editor.close();
            continue;
        }
        std::string line;
        for (;;) {
            if (!g_editor.readLine(line, timeoutMs)) {
                bool closed = !g_editor;
                g_editor.close();
                if (closed && attempt == 0) break; // editor restarted: try again on a new connection
                error = closed ? "The editor closed the connection (did it quit or crash?)"
                               : "The editor didn't answer within " + std::to_string(timeoutMs / 1000) + " s";
                return false;
            }
            Json reply = Json::parse(line, nullptr, false);
            if (reply.is_discarded()) continue;
            if (reply.value("id", Json()) != Json(id)) continue; // a late answer to an earlier, timed-out request
            if (reply.contains("error")) {
                error = reply["error"].is_string() ? reply["error"].get<std::string>() : reply["error"].dump();
                return false;
            }
            result = reply.value("result", Json::object());
            return true;
        }
    }
    error = "Lost the connection to the editor";
    return false;
}

// --- Running programs ------------------------------------------------------------------

std::string quote(const std::string& s) { return "\"" + s + "\""; }

// The cmake / ctest this server was configured with (Visual Studio's own copy isn't on
// PATH outside a developer prompt), else whatever PATH finds.
std::string tool(const char* baked, const char* name) {
    std::error_code ec;
    if (fs::exists(baked, ec)) return quote(baked);
    return name;
}

// Runs a command line, returns its exit code and combined output.
int runCommand(std::string cmd, std::string& output) {
#ifdef _WIN32
    cmd = "\"" + cmd + " 2>&1\""; // cmd /c strips the outer quotes
#else
    cmd += " 2>&1";
#endif
    output.clear();
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) return -1;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), p)) > 0) output.append(buf, n);
    int status = pclose(p);
#ifndef _WIN32
    if (WIFEXITED(status)) status = WEXITSTATUS(status);
#endif
    return status;
}

std::string tailLines(const std::string& text, size_t maxLines) {
    size_t pos = text.size(), count = 0;
    while (pos > 0 && count <= maxLines) {
        pos = text.rfind('\n', pos - 1);
        if (pos == std::string::npos) return text;
        ++count;
    }
    return "...\n" + text.substr(pos + 1);
}

bool launchDetached(const std::string& exe, const std::vector<std::string>& args, std::string& error) {
    std::string workDir = fs::path(exe).parent_path().string();
#ifdef _WIN32
    std::string cmd = quote(exe);
    for (const auto& a : args) cmd += " " + quote(a);
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<char> line(cmd.begin(), cmd.end());
    line.push_back(0);
    if (!CreateProcessA(exe.c_str(), line.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP,
                        nullptr, workDir.c_str(), &si, &pi)) {
        error = "CreateProcess failed (" + std::to_string(GetLastError()) + ")";
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
#else
    pid_t pid = fork();
    if (pid < 0) {
        error = "fork failed";
        return false;
    }
    if (pid == 0) {
        setsid();
        if (pid_t again = fork(); again != 0) _exit(again < 0 ? 1 : 0); // orphan the editor so it isn't our zombie
        int devnull = open("/dev/null", O_RDWR);
        dup2(devnull, 0);
        dup2(devnull, 1);
        dup2(devnull, 2);
        if (chdir(workDir.c_str()) != 0) _exit(127);
        std::vector<char*> argv;
        argv.push_back(const_cast<char*>(exe.c_str()));
        for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        execv(exe.c_str(), argv.data());
        _exit(127);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return true;
#endif
}

// --- Images -----------------------------------------------------------------------------

std::string base64(const unsigned char* data, size_t size) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((size + 2) / 3 * 4);
    for (size_t i = 0; i < size; i += 3) {
        unsigned v = data[i] << 16;
        if (i + 1 < size) v |= data[i + 1] << 8;
        if (i + 2 < size) v |= data[i + 2];
        out += t[(v >> 18) & 63];
        out += t[(v >> 12) & 63];
        out += i + 1 < size ? t[(v >> 6) & 63] : '=';
        out += i + 2 < size ? t[v & 63] : '=';
    }
    return out;
}

void appendBytes(void* ctx, void* data, int size) {
    auto* out = static_cast<std::vector<unsigned char>*>(ctx);
    out->insert(out->end(), static_cast<unsigned char*>(data), static_cast<unsigned char*>(data) + size);
}

// Loads a PNG, box-filters it down to maxWidth and returns it as JPEG (small enough for a tool result).
bool imageForClaude(const std::string& path, int maxWidth, std::string& b64, std::string& mime, int& outW, int& outH) {
    int w = 0, h = 0, n = 0;
    unsigned char* px = stbi_load(path.c_str(), &w, &h, &n, 3);
    if (!px) return false;
    int factor = 1;
    while (w / factor > maxWidth) ++factor;
    int dw = w / factor, dh = h / factor;
    std::vector<unsigned char> small(static_cast<size_t>(dw) * dh * 3);
    for (int y = 0; y < dh; ++y)
        for (int x = 0; x < dw; ++x)
            for (int c = 0; c < 3; ++c) {
                unsigned sum = 0;
                for (int sy = 0; sy < factor; ++sy)
                    for (int sx = 0; sx < factor; ++sx)
                        sum += px[(static_cast<size_t>(y * factor + sy) * w + (x * factor + sx)) * 3 + c];
                small[(static_cast<size_t>(y) * dw + x) * 3 + c] = static_cast<unsigned char>(sum / (factor * factor));
            }
    stbi_image_free(px);
    std::vector<unsigned char> jpg;
    stbi_write_jpg_to_func(appendBytes, &jpg, dw, dh, 3, small.data(), 88);
    b64 = base64(jpg.data(), jpg.size());
    mime = "image/jpeg";
    outW = dw;
    outH = dh;
    return !jpg.empty();
}

// --- Tools ------------------------------------------------------------------------------

Json g_tools;

Json textResult(const std::string& text, bool isError = false) {
    return Json{{"content", Json::array({Json{{"type", "text"}, {"text", text}}})}, {"isError", isError}};
}

Json jsonResult(const Json& value) { return textResult(value.dump(2)); }

// The default editor, or a game's own editor (e.g. "relief_editor"), which is built next to it.
std::string editorPath(const std::string& app = {}) {
    if (app.empty() || g_cfg.editor.empty()) return g_cfg.editor;
    fs::path def(g_cfg.editor);
    if (app == def.stem().string()) return g_cfg.editor;
    return (def.parent_path() / (app + def.extension().string())).string();
}

// The editors that are built: the default one and every *_editor next to it.
Json builtEditors() {
    Json names = Json::array();
    if (g_cfg.editor.empty()) return names;
    fs::path def(g_cfg.editor);
    std::error_code ec;
    if (fs::exists(def, ec)) names.push_back(def.stem().string());
    for (auto it = fs::directory_iterator(def.parent_path(), ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        const fs::path& p = it->path();
        if (p.extension() == def.extension() && p.stem().string().ends_with("_editor") && p.stem() != def.stem())
            names.push_back(p.stem().string());
    }
    return names;
}

Json toolEditorStatus() {
    Json out;
    out["server"] = {{"version", kServerVersion}, {"port", g_cfg.port}, {"repo", g_cfg.repo}, {"buildDir", g_cfg.buildDir},
                     {"config", g_cfg.config}, {"editor", editorPath()}, {"builtEditors", builtEditors()}};
    Json status;
    std::string error;
    if (editorCall("get_status", {}, status, error, 5000)) {
        out["editorRunning"] = true;
        out["editor"] = status;
    } else {
        out["editorRunning"] = false;
        out["note"] = error;
    }
    return jsonResult(out);
}

Json toolEditorLaunch(const Json& args) {
    Json status;
    std::string error;
    const std::string app = args.value("app", std::string());
    if (app.find_first_of("/\\:.") != std::string::npos) return textResult("'app' is a name such as relief_editor, not a path", true);
    if (editorCall("get_status", {}, status, error, 3000)) {
        const std::string running = status.value("app", std::string("editor"));
        if (!app.empty() && app != running)
            return textResult("'" + running + "' is already running: call quit_editor first, then launch '" + app + "'.", true);
        if (args.contains("scene")) {
            Json r;
            if (!editorCall("open_scene", {{"path", args["scene"]}}, r, error)) return textResult("The editor is already running, but opening the scene failed: " + error, true);
            status = r;
        }
        return jsonResult(Json{{"alreadyRunning", true}, {"editor", status}});
    }
    std::string exe = editorPath(app);
    std::error_code ec;
    if (exe.empty() || !fs::exists(exe, ec))
        return textResult("Can't find the editor executable ('" + exe + "'). Build it (build with target " + (app.empty() ? std::string("editor") : app) + ") or start standard_mcp with --editor PATH.", true);
    std::vector<std::string> argv;
    if (args.contains("project")) { argv.push_back("--project"); argv.push_back(args["project"].get<std::string>()); }
    if (args.contains("scene")) { argv.push_back("--scene"); argv.push_back(args["scene"].get<std::string>()); }
    argv.push_back("--remote-port");
    argv.push_back(std::to_string(g_cfg.port));
    if (args.contains("args"))
        for (const auto& a : args["args"]) argv.push_back(a.get<std::string>());
    if (!launchDetached(exe, argv, error)) return textResult("Couldn't start the editor: " + error, true);
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(90);
    while (std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        if (editorCall("get_status", {}, status, error, 3000)) return jsonResult(Json{{"started", true}, {"editor", status}});
    }
    return textResult("Started " + exe + " but it didn't answer within 90 s. It may have failed to start (no GPU?) or another program holds port " +
                          std::to_string(g_cfg.port) + ".",
                      true);
}

Json toolBuild(const Json& args) {
    if (g_cfg.buildDir.empty()) return textResult("No build folder configured (start standard_mcp with --build-dir).", true);
    std::string config = args.value("config", g_cfg.config);
    std::string cmd = tool(SD_MCP_CMAKE, "cmake") + " --build " + quote(g_cfg.buildDir);
    if (!config.empty()) cmd += " --config " + config;
    if (args.contains("target")) cmd += " --target " + args["target"].get<std::string>();
    cmd += " --parallel";
    std::string output;
    auto start = std::chrono::steady_clock::now();
    int code = runCommand(cmd, output);
    float secs = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
    std::string head = (code == 0 ? "Build succeeded" : "Build FAILED (exit code " + std::to_string(code) + ")") + std::string(" in ") +
                       std::to_string(static_cast<int>(secs)) + " s.\n$ " + cmd + "\n";
    // Errors first: they are what matters when a long log is cut.
    std::string errors;
    size_t lines = 0, pos = 0;
    while (pos < output.size() && lines < 60) {
        size_t nl = output.find('\n', pos);
        std::string line = output.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        if (line.find("error") != std::string::npos || line.find("FAILED") != std::string::npos) {
            errors += line + "\n";
            ++lines;
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    if (code != 0 && !errors.empty()) head += "\nError lines:\n" + errors;
    return textResult(head + "\nEnd of output:\n" + tailLines(output, code == 0 ? 15 : 80), code != 0);
}

Json toolRunTests(const Json& args) {
    if (g_cfg.buildDir.empty()) return textResult("No build folder configured (start standard_mcp with --build-dir).", true);
    std::string config = args.value("config", g_cfg.config);
    std::string cmd = tool(SD_MCP_CTEST, "ctest") + " --test-dir " + quote(g_cfg.buildDir) + " --output-on-failure --no-tests=error";
    if (!config.empty()) cmd += " -C " + config;
    cmd += " -L " + quote(args.value("label", std::string("unit")));
    if (args.contains("regex")) cmd += " -R " + quote(args["regex"].get<std::string>());
    std::string output;
    int code = runCommand(cmd, output);
    if (code != 0 && output.find("No tests were found") != std::string::npos)
        return textResult("No tests matched. If the test program isn't built yet, call build with target engine_tests, then run_tests again.\n$ " +
                              cmd + "\n\n" + tailLines(output, 20),
                          true);
    return textResult((code == 0 ? "Tests passed.\n" : "Tests FAILED (exit code " + std::to_string(code) + ").\n") + "$ " + cmd + "\n\n" +
                          tailLines(output, 120),
                      code != 0);
}

Json toolScreenshot(Json args) {
    int maxWidth = std::max(64, args.value("maxWidth", 1280));
    args.erase("maxWidth");
    std::string saveTo = args.value("saveTo", std::string());
    args.erase("saveTo");
    static int counter = 0;
    std::error_code ec;
    fs::path dir = fs::temp_directory_path(ec) / "standard_mcp";
    fs::create_directories(dir, ec);
    std::string path = saveTo.empty() ? (dir / ("shot_" + std::to_string(counter++ % 20) + ".png")).string()
                                      : fs::absolute(saveTo, ec).string();
    args["path"] = path;
    if (!args.contains("waitFrames")) args["waitFrames"] = 2;
    Json result;
    std::string error;
    if (!editorCall("screenshot", args, result, error, 30000)) return textResult(error, true);
    std::string b64, mime;
    int w = 0, h = 0;
    if (!imageForClaude(path, maxWidth, b64, mime, w, h)) return textResult("Captured " + path + " but couldn't read it back.", true);
    Json content = Json::array();
    content.push_back(Json{{"type", "image"}, {"data", b64}, {"mimeType", mime}});
    content.push_back(Json{{"type", "text"},
                           {"text", "Screenshot (" + args.value("kind", std::string("viewport")) + "), full size PNG at " + path + ", shown at " +
                                        std::to_string(w) + "x" + std::to_string(h) + "."}});
    return Json{{"content", content}, {"isError", false}};
}

Json callTool(const std::string& name, const Json& args) {
    const Json* def = nullptr;
    for (const Json& t : g_tools)
        if (t["name"] == name) def = &t;
    if (!def) return textResult("Unknown tool '" + name + "'", true);
    if (name == "editor_status") return toolEditorStatus();
    if (name == "editor_launch") return toolEditorLaunch(args);
    if (name == "build") return toolBuild(args);
    if (name == "run_tests") return toolRunTests(args);
    if (name == "screenshot") return toolScreenshot(args);
    // Everything else goes to the editor under the same name.
    Json result;
    std::string error;
    int timeout = name == "wait" ? 75000 : 30000;
    if (!editorCall(name, args, result, error, timeout)) return textResult(error, true);
    return jsonResult(result);
}

Json toolList() {
    Json list = Json::array();
    for (const Json& t : g_tools) {
        Json copy = t;
        copy.erase("host");
        copy.erase("editor");
        list.push_back(std::move(copy));
    }
    return list;
}

// --- MCP (JSON-RPC 2.0 over stdio, one message per line) --------------------------------

std::mutex g_outMutex;

void sendMessage(const Json& msg) {
    std::lock_guard lock(g_outMutex);
    std::string s = msg.dump(-1, ' ', false, Json::error_handler_t::replace);
    std::fwrite(s.data(), 1, s.size(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

Json handle(const Json& msg) {
    const std::string method = msg.value("method", std::string());
    const Json params = msg.value("params", Json::object());
    if (method == "initialize") {
        static const char* known[] = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};
        std::string version = params.value("protocolVersion", std::string(known[0]));
        if (std::find(std::begin(known), std::end(known), version) == std::end(known)) version = known[0];
        return Json{{"protocolVersion", version},
                    {"capabilities", {{"tools", Json::object()}}},
                    {"serverInfo", {{"name", "standard-editor"}, {"title", "Standard Editor"}, {"version", kServerVersion}}},
                    {"instructions",
                     "Drives the Standard game engine's editor. Start with editor_status (or editor_launch). Entities are "
                     "referred to by id or name; list_component_types shows every component's fields. Edits are undoable "
                     "and mark the scene dirty: save_scene writes them. Use screenshot to see the result."}};
    }
    if (method == "ping") return Json::object();
    if (method == "tools/list") return Json{{"tools", toolList()}};
    if (method == "tools/call") return callTool(params.value("name", std::string()), params.value("arguments", Json::object()));
    throw std::invalid_argument("Method not found: " + method);
}

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--port") g_cfg.port = std::atoi(next().c_str());
        else if (a == "--repo") g_cfg.repo = next();
        else if (a == "--build-dir") g_cfg.buildDir = next();
        else if (a == "--config") g_cfg.config = next();
        else if (a == "--editor") g_cfg.editor = next();
        else if (a == "--help" || a == "-h") {
            std::cerr << "standard_mcp [--port N] [--repo DIR] [--build-dir DIR] [--config CFG] [--editor PATH]\n"
                         "MCP server (stdio) for the Standard editor. Register it with Claude; see tools/mcp/README.md.\n";
            return 0;
        } else if (a == "--version") {
            std::cout << kServerVersion << "\n";
            return 0;
        }
    }
    if (const char* p = std::getenv("SD_REMOTE_PORT")) g_cfg.port = std::atoi(p);
    g_tools = Json::parse(kToolsJson);
    logErr("ready (editor port " + std::to_string(g_cfg.port) + ", build " + g_cfg.buildDir + ")");

    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        Json msg = Json::parse(line, nullptr, false);
        if (msg.is_discarded()) {
            sendMessage(Json{{"jsonrpc", "2.0"}, {"id", nullptr}, {"error", {{"code", -32700}, {"message", "Parse error"}}}});
            continue;
        }
        if (!msg.contains("id") || !msg.contains("method")) continue; // notifications and stray responses
        Json reply{{"jsonrpc", "2.0"}, {"id", msg["id"]}};
        try {
            reply["result"] = handle(msg);
        } catch (const std::invalid_argument& e) {
            reply["error"] = {{"code", -32601}, {"message", e.what()}};
        } catch (const std::exception& e) {
            reply["error"] = {{"code", -32603}, {"message", e.what()}};
        }
        sendMessage(reply);
    }
    return 0;
}
