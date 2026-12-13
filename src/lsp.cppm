// SPDX-License-Identifier: MIT
// darksister.lsp - a small Language Server Protocol client (JSON-RPC over stdio) for servers that check documents: it keeps the
// server's copy of a file up to date, receives diagnostics, asks for quick fixes and answers the server's own requests.
//
// Single-threaded from the program's side: call pump() from the event loop. Only the writing to the server runs on a thread of its
// own, so a busy server never stalls the program.
export module darksister.lsp;
import std;
import darksister.json;
import darksister.process;

export namespace darksister::lsp {

// Positions are the protocol's: 0-based lines and UTF-16 columns.
struct Diagnostic {
    int line = 0, col = 0, endLine = 0, endCol = 0;
    int severity = 3;                  // 1 error, 2 warning, 3 information, 4 hint
    std::string message, code, source;
    json::Value raw;                   // as received, to be handed back when asking for fixes
};
struct Edit { int line = 0, col = 0, endLine = 0, endCol = 0; std::string text; };
// A quick fix: either edits of the file, or a command the server expects the program to carry out itself.
struct Action {
    std::string title;
    std::vector<Edit> edits;
    std::string command;
    json::Value arguments;
};

// Protocol columns (UTF-16 code units) <-> byte columns of a UTF-8 line.
int utf16Column(std::string_view line, int byteColumn);
int byteColumn(std::string_view line, int utf16);
std::string pathToUri(std::string_view path);
std::string uriToPath(std::string_view uri);

class Client {
public:
    std::function<void(const std::string& path, std::vector<Diagnostic>)> onDiagnostics;
    // A request from the server ("workspace/configuration", ...); what it returns is the answer. Without it the answer is null.
    std::function<json::Value(const std::string& method, const json::Value& params)> onRequest;

    Client() = default;
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;
    ~Client() { onDiagnostics = nullptr; onRequest = nullptr; stop(); }

    std::expected<void, std::string> start(const std::vector<std::string>& argv, const std::string& rootPath, const std::string& clientName);
    void stop();
    bool running() const { return proc_ != nullptr; }
    bool ready() const { return ready_; }
    bool failed() const { return failed_; }     // the server exited or stopped answering; start() tries again
    void pump();

    void didOpen(const std::string& path, const std::string& languageId, int version, const std::string& text);
    void didChange(const std::string& path, int version, const std::string& text);
    void didClose(const std::string& path);
    void configurationChanged();                 // the server asks for its settings again
    void quickFixes(const std::string& path, const Diagnostic& d, std::function<void(std::vector<Action>)> done);

private:
    struct Writer {
        std::mutex m;
        std::condition_variable cv;
        std::deque<std::string> queue;
        bool stop = false;
        std::atomic<bool> failed{false};
    };
    void send(const json::Value& message);                       // now, ready or not
    void notify(const std::string& method, json::Value params);  // held back until the server has answered initialize
    void request(const std::string& method, json::Value params, std::function<void(const json::Value&, bool error)> done);
    void handle(const json::Value& message);
    void parse();

    std::unique_ptr<Process> proc_;
    std::shared_ptr<Writer> writer_;
    std::thread thread_;
    std::string buffer_;
    std::vector<json::Value> held_;
    std::unordered_map<int, std::function<void(const json::Value&, bool)>> pending_;
    int nextId_ = 1;
    bool ready_ = false, failed_ = false;
};

}  // namespace darksister::lsp
