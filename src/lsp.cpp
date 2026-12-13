// SPDX-License-Identifier: MIT
// lsp - implementation of module darksister.lsp.
module;
#include <unistd.h>
module darksister.lsp;
import std;
import darksister.json;
import darksister.process;
import darksister.util;

namespace darksister::lsp {

int utf16Column(std::string_view line, int byteColumnAt) {
    int units = 0;
    const std::size_t end = std::min<std::size_t>(static_cast<std::size_t>(std::max(0, byteColumnAt)), line.size());
    for (std::size_t i = 0; i < end;) units += decodeUtf8(line, i) >= 0x10000 ? 2 : 1;
    return units;
}

int byteColumn(std::string_view line, int utf16) {
    int units = 0;
    std::size_t i = 0;
    while (i < line.size() && units < utf16) units += decodeUtf8(line, i) >= 0x10000 ? 2 : 1;
    return static_cast<int>(i);
}

std::string pathToUri(std::string_view path) {
    std::string out = "file://";
    for (const unsigned char c : path) {
        if (std::isalnum(c) || c == '/' || c == '-' || c == '_' || c == '.' || c == '~') out += static_cast<char>(c);
        else out += std::format("%{:02X}", c);
    }
    return out;
}

std::string uriToPath(std::string_view uri) {
    if (uri.starts_with("file://")) uri.remove_prefix(7);
    std::string out;
    for (std::size_t i = 0; i < uri.size(); ++i) {
        unsigned v = 0;
        if (uri[i] == '%' && i + 2 < uri.size() && std::from_chars(uri.data() + i + 1, uri.data() + i + 3, v, 16).ptr == uri.data() + i + 3) {
            out += static_cast<char>(v);
            i += 2;
        } else out += uri[i];
    }
    return out;
}

namespace {

constexpr std::size_t kMaxMessage = 64u << 20;

json::Value textDocument(const std::string& path) { return json::object().set("uri", pathToUri(path)); }

Edit toEdit(const json::Value& e) {
    return {e["range"]["start"]["line"].integer(), e["range"]["start"]["character"].integer(),
            e["range"]["end"]["line"].integer(), e["range"]["end"]["character"].integer(), e["newText"].str()};
}

}  // namespace

std::expected<void, std::string> Client::start(const std::vector<std::string>& argv, const std::string& rootPath, const std::string& clientName) {
    stop();
    failed_ = false;
    ProcessOptions o;
    o.argv = argv;
    o.cwd = rootPath;
    o.pipeStdin = true;
    o.mergeStderr = false;
    o.niceLevel = 5;   // checking never competes with typing
    proc_ = std::make_unique<Process>();
    if (auto r = proc_->start(o); !r) { proc_.reset(); failed_ = true; return std::unexpected(r.error()); }
    writer_ = std::make_shared<Writer>();
    thread_ = std::thread([w = writer_, p = proc_.get()] {
        std::unique_lock lk(w->m);
        while (true) {
            w->cv.wait(lk, [&] { return w->stop || !w->queue.empty(); });
            if (w->stop) return;
            const std::string message = std::move(w->queue.front());
            w->queue.pop_front();
            lk.unlock();
            const bool ok = p->write(message, 60000);
            lk.lock();
            if (!ok) { w->failed = true; return; }
        }
    });

    auto capabilities = json::object();
    capabilities.set("textDocument", json::object()
                                         .set("publishDiagnostics", json::object())
                                         .set("codeAction", json::object().set("codeActionLiteralSupport", json::object().set(
                                             "codeActionKind", json::object().set("valueSet", json::array().push("quickfix"))))));
    capabilities.set("workspace", json::object().set("configuration", true).set("workspaceEdit", json::object().set("documentChanges", true)));
    auto params = json::object();
    params.set("processId", static_cast<long>(::getpid()))
        .set("clientInfo", json::object().set("name", clientName))
        .set("rootUri", pathToUri(rootPath))
        .set("capabilities", std::move(capabilities));
    const int id = nextId_++;
    pending_[id] = [this](const json::Value&, bool error) {
        if (error) { failed_ = true; return; }
        send(json::object().set("jsonrpc", "2.0").set("method", "initialized").set("params", json::object()));
        ready_ = true;
        for (const auto& m : held_) send(m);
        held_.clear();
    };
    send(json::object().set("jsonrpc", "2.0").set("id", id).set("method", "initialize").set("params", std::move(params)));
    return {};
}

void Client::stop() {
    if (writer_) {
        { std::lock_guard lk(writer_->m); writer_->stop = true; writer_->queue.clear(); }
        writer_->cv.notify_all();
    }
    if (proc_) proc_->terminate();   // ends a write that waits for a busy server
    if (thread_.joinable()) thread_.join();
    writer_.reset();
    proc_.reset();
    buffer_.clear();
    held_.clear();
    pending_.clear();
    ready_ = false;
}

void Client::send(const json::Value& message) {
    if (!writer_) return;
    const std::string body = json::dump(message);
    {
        std::lock_guard lk(writer_->m);
        writer_->queue.push_back(std::format("Content-Length: {}\r\n\r\n{}", body.size(), body));
    }
    writer_->cv.notify_one();
}

void Client::notify(const std::string& method, json::Value params) {
    auto m = json::object();
    m.set("jsonrpc", "2.0").set("method", method).set("params", std::move(params));
    if (ready_) send(m);
    else held_.push_back(std::move(m));
}

void Client::request(const std::string& method, json::Value params, std::function<void(const json::Value&, bool)> done) {
    if (!ready_) { done(json::Value(), true); return; }
    const int id = nextId_++;
    pending_[id] = std::move(done);
    send(json::object().set("jsonrpc", "2.0").set("id", id).set("method", method).set("params", std::move(params)));
}

void Client::didOpen(const std::string& path, const std::string& languageId, int version, const std::string& text) {
    if (!proc_) return;
    auto td = textDocument(path);
    td.set("languageId", languageId).set("version", version).set("text", text);
    notify("textDocument/didOpen", json::object().set("textDocument", std::move(td)));
}

void Client::didChange(const std::string& path, int version, const std::string& text) {
    if (!proc_) return;
    auto td = textDocument(path);
    td.set("version", version);
    notify("textDocument/didChange", json::object().set("textDocument", std::move(td))
                                         .set("contentChanges", json::array().push(json::object().set("text", text))));
}

void Client::didClose(const std::string& path) {
    if (proc_) notify("textDocument/didClose", json::object().set("textDocument", textDocument(path)));
}

void Client::configurationChanged() {
    if (proc_) notify("workspace/didChangeConfiguration", json::object().set("settings", json::object()));
}

void Client::quickFixes(const std::string& path, const Diagnostic& d, std::function<void(std::vector<Action>)> done) {
    auto params = json::object();
    params.set("textDocument", textDocument(path))
        .set("range", d.raw["range"])
        .set("context", json::object().set("diagnostics", json::array().push(d.raw)));
    request("textDocument/codeAction", std::move(params), [done = std::move(done), path](const json::Value& r, bool error) {
        std::vector<Action> out;
        if (!error && r.isArray())
            for (const auto& a : *r.array()) {
                Action x;
                x.title = a["title"].str();
                auto add = [&](const std::string& uri, const json::Value& edits) {
                    if (uriToPath(uri) != path) return;
                    if (const auto* list = edits.array())
                        for (const auto& e : *list) x.edits.push_back(toEdit(e));
                };
                if (const auto* changes = a["edit"]["changes"].object())
                    for (const auto& [uri, edits] : *changes) add(uri, edits);
                if (const auto* docs = a["edit"]["documentChanges"].array())
                    for (const auto& c : *docs) add(c["textDocument"]["uri"].str(), c["edits"]);
                const json::Value& cmd = a["command"];   // a CodeAction holds a Command object, a bare Command a name
                if (cmd.isString()) { x.command = cmd.str(); x.arguments = a["arguments"]; }
                else if (cmd.isObject()) { x.command = cmd["command"].str(); x.arguments = cmd["arguments"]; }
                if (!x.edits.empty() || !x.command.empty()) out.push_back(std::move(x));
            }
        done(std::move(out));
    });
}

void Client::pump() {
    if (!proc_) return;
    const long n = proc_->read(buffer_);
    parse();
    if (n == 0 || (writer_ && writer_->failed)) {   // the server is gone
        stop();
        failed_ = true;
    }
}

void Client::parse() {
    while (true) {
        const auto headerEnd = buffer_.find("\r\n\r\n");
        if (headerEnd == std::string::npos) return;
        std::size_t length = 0;
        const auto at = buffer_.find("Content-Length:");
        if (at == std::string::npos || at > headerEnd) { buffer_.erase(0, headerEnd + 4); continue; }
        std::size_t from = at + 15;
        while (from < headerEnd && buffer_[from] == ' ') ++from;
        if (std::from_chars(buffer_.data() + from, buffer_.data() + headerEnd, length).ec != std::errc() || length > kMaxMessage) { buffer_.clear(); return; }
        if (buffer_.size() < headerEnd + 4 + length) return;
        const std::string body = buffer_.substr(headerEnd + 4, length);
        buffer_.erase(0, headerEnd + 4 + length);
        if (const auto message = json::parse(body)) handle(*message);
    }
}

void Client::handle(const json::Value& m) {
    const bool hasMethod = m["method"].isString(), hasId = !m["id"].isNull();
    if (hasMethod && hasId) {   // the server asks: always answer, or it waits for ever
        json::Value result = onRequest ? onRequest(m["method"].str(), m["params"]) : json::Value();
        send(json::object().set("jsonrpc", "2.0").set("id", m["id"]).set("result", std::move(result)));
    } else if (hasMethod) {
        if (m["method"].str() != "textDocument/publishDiagnostics" || !onDiagnostics) return;
        std::vector<Diagnostic> out;
        if (const auto* list = m["params"]["diagnostics"].array())
            for (const auto& d : *list) {
                Diagnostic x;
                const Edit range = toEdit(d);
                x.line = range.line; x.col = range.col; x.endLine = range.endLine; x.endCol = range.endCol;
                x.severity = d["severity"].integer(3);
                x.message = d["message"].str();
                x.source = d["source"].str();
                x.code = d["code"].str();
                x.raw = d;
                out.push_back(std::move(x));
            }
        onDiagnostics(uriToPath(m["params"]["uri"].str()), std::move(out));
    } else if (hasId) {   // an answer to one of ours
        const auto it = pending_.find(m["id"].integer(-1));
        if (it == pending_.end()) return;
        const auto done = std::move(it->second);
        pending_.erase(it);
        done(m["result"], !m["error"].isNull());
    }
}

}  // namespace darksister::lsp
