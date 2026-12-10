// SPDX-License-Identifier: MIT
module;
#include <stdlib.h>
#include <sys/utsname.h>
#include <unistd.h>
module darksister.toolchain;
import std;
import darksister.process;
import darksister.util;

namespace fs = std::filesystem;

namespace darksister::toolchain {

namespace {
Config& cfg() { static Config c; return c; }

// ---- a small JSON reader, enough for GitHub's release document
struct J {
    enum Kind { Null, Bool, Num, Str, Arr, Obj } kind = Null;
    double num = 0;
    std::string str;
    std::vector<J> arr;
    std::vector<std::pair<std::string, J>> obj;
    const J& at(std::string_view k) const {
        static const J none;
        for (const auto& [n, v] : obj) if (n == k) return v;
        return none;
    }
};

struct JP {
    std::string_view s;
    std::size_t i = 0;
    void ws() { while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i; }
    bool parse(J& out, int depth = 0) {
        ws();
        if (i >= s.size() || depth > 64) return false;
        const char c = s[i];
        if (c == '{') {
            ++i; out.kind = J::Obj;
            ws();
            if (i < s.size() && s[i] == '}') { ++i; return true; }
            while (true) {
                ws();
                J key;
                if (!string(key.str)) return false;
                ws();
                if (i >= s.size() || s[i++] != ':') return false;
                J v;
                if (!parse(v, depth + 1)) return false;
                out.obj.emplace_back(std::move(key.str), std::move(v));
                ws();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == '}') { ++i; return true; }
                return false;
            }
        }
        if (c == '[') {
            ++i; out.kind = J::Arr;
            ws();
            if (i < s.size() && s[i] == ']') { ++i; return true; }
            while (true) {
                J v;
                if (!parse(v, depth + 1)) return false;
                out.arr.push_back(std::move(v));
                ws();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == ']') { ++i; return true; }
                return false;
            }
        }
        if (c == '"') { out.kind = J::Str; return string(out.str); }
        if (s.substr(i, 4) == "true") { i += 4; out.kind = J::Bool; out.num = 1; return true; }
        if (s.substr(i, 5) == "false") { i += 5; out.kind = J::Bool; return true; }
        if (s.substr(i, 4) == "null") { i += 4; return true; }
        const std::size_t st = i;
        while (i < s.size() && (std::isdigit(static_cast<unsigned char>(s[i])) || s[i] == '-' || s[i] == '+' || s[i] == '.' || s[i] == 'e' || s[i] == 'E')) ++i;
        if (i == st) return false;
        out.kind = J::Num;
        out.num = std::strtod(std::string(s.substr(st, i - st)).c_str(), nullptr);
        return true;
    }
    bool string(std::string& o) {
        if (i >= s.size() || s[i] != '"') return false;
        ++i;
        while (i < s.size() && s[i] != '"') {
            if (s[i] == '\\' && i + 1 < s.size()) {
                ++i;
                switch (s[i]) { case 'n': o += '\n'; break; case 't': o += '\t'; break; case 'u': i += 4; o += '?'; break; default: o += s[i]; }
            } else o += s[i];
            ++i;
        }
        if (i >= s.size()) return false;
        ++i;
        return true;
    }
};
}  // namespace

void configure(Config c) { cfg() = std::move(c); }
const Config& config() { return cfg(); }

static std::string upper(std::string s) { for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; }

std::vector<std::string> toolDirs() {
    std::vector<std::string> out;
    auto add = [&](const fs::path& p) { std::error_code ec; if (fs::is_directory(p, ec)) out.push_back(p.string()); };
    const std::string app = cfg().app;
    if (const char* d = std::getenv((upper(app) + "_TOOLS_DIR").c_str()); d && *d) add(fs::path(d) / "bin");
    std::error_code ec;
    const fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec && exe.has_parent_path()) {
        add(exe.parent_path().parent_path() / "libexec" / app / "bin");
        add(exe.parent_path() / "tools/bin");
        add(exe.parent_path() / "bin");   // a program built or copied next to the executable
    }
    if (const std::string r = toolsRoot(); !r.empty()) add(fs::path(r) / "bin");
    return out;
}

std::string toolsRoot() {
    if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x) return (fs::path(x) / cfg().app / "tools").string();
    if (const char* h = std::getenv("HOME"); h && *h) return (fs::path(h) / ".local/share" / cfg().app / "tools").string();
    return {};
}

void init() {
    const auto dirs = toolDirs();
    if (dirs.empty()) return;
    std::string path;
    const char* old = std::getenv("PATH");
    const std::string cur = old ? old : "";
    for (const auto& d : dirs)
        if ((":" + cur + ":").find(":" + d + ":") == std::string::npos) path += d + ":";   // idempotent
    if (path.empty()) return;
    path += old && *old ? old : "/usr/local/bin:/usr/bin:/bin";
    ::setenv("PATH", path.c_str(), 1);
}

std::string parseVersion(std::string_view s) {
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(s[i])) || (i > 0 && (std::isalnum(static_cast<unsigned char>(s[i - 1])) || s[i - 1] == '.'))) continue;
        std::size_t j = i;
        while (j < s.size() && std::isdigit(static_cast<unsigned char>(s[j]))) ++j;
        if (j + 1 < s.size() && s[j] == '.' && std::isdigit(static_cast<unsigned char>(s[j + 1]))) {
            while (j < s.size() && (std::isdigit(static_cast<unsigned char>(s[j])) || s[j] == '.')) ++j;
            std::string v(s.substr(i, j - i));
            while (!v.empty() && v.back() == '.') v.pop_back();
            return v;
        }
        i = j;
    }
    return {};
}

bool versionAtLeast(std::string_view version, int major, int minor) {
    if (major == 0 && minor == 0) return true;
    int parts[2] = {0, 0};
    int idx = 0;
    for (char c : version) {
        if (c == '.') { if (++idx > 1) break; }
        else if (std::isdigit(static_cast<unsigned char>(c))) parts[idx] = parts[idx] * 10 + (c - '0');
        else break;
    }
    return parts[0] > major || (parts[0] == major && parts[1] >= minor);
}

Distro parseOsRelease(std::string_view text) {
    Distro d;
    std::string like;
    std::size_t pos = 0;
    while (pos < text.size()) {
        auto nl = text.find('\n', pos);
        std::string_view line = text.substr(pos, nl == std::string_view::npos ? nl : nl - pos);
        pos = nl == std::string_view::npos ? text.size() : nl + 1;
        auto eq = line.find('=');
        if (eq == std::string_view::npos) continue;
        std::string key(line.substr(0, eq)), val(line.substr(eq + 1));
        if (val.size() >= 2 && (val.front() == '"' || val.front() == '\'')) val = val.substr(1, val.size() - 2);
        if (key == "ID") d.id = val;
        else if (key == "ID_LIKE") like = val;
        else if (key == "PRETTY_NAME") d.name = val;
    }
    auto has = [&](std::string_view w) {
        std::string all = d.id + " " + like;
        for (std::size_t i = all.find(w); i != std::string::npos; i = all.find(w, i + 1)) {
            const bool l = i == 0 || all[i - 1] == ' ', r = i + w.size() >= all.size() || all[i + w.size()] == ' ';
            if (l && r) return true;
        }
        return false;
    };
    if (has("fedora") || has("rhel") || has("centos") || has("nobara") || has("rocky") || has("almalinux")) d.manager = "dnf";
    else if (has("debian") || has("ubuntu") || has("linuxmint") || has("pop")) d.manager = "apt";
    else if (has("arch") || has("manjaro") || has("endeavouros") || has("cachyos")) d.manager = "pacman";
    else if (has("suse") || has("opensuse") || has("sles")) d.manager = "zypper";
    else if (has("alpine")) d.manager = "apk";
    if (d.name.empty()) d.name = d.id.empty() ? "Linux" : d.id;
    return d;
}

Distro distro() {
    auto text = readFile("/etc/os-release");
    if (!text) text = readFile("/usr/lib/os-release");
    return parseOsRelease(text.value_or(""));
}

std::vector<Status> detect() {
    const auto dirs = toolDirs();
    std::vector<Status> out;
    for (const Tool& t : cfg().tools) {
        Status s;
        s.tool = t;
        if (auto p = findExecutable(t.id)) {
            s.found = true;
            s.path = *p;
            s.bundled = std::ranges::any_of(dirs, [&](const std::string& d) { return s.path.starts_with(d + "/"); });
            ProcessOptions o;
            o.argv = {s.path, t.versionArg};
            o.mergeStderr = true;   // some programs print their version to stderr
            auto r = Process::runCapture(o, 4000);
            s.version = parseVersion(r.output.substr(0, r.output.find('\n') == std::string::npos ? r.output.size() : r.output.find('\n')));
            if (s.version.empty()) s.version = parseVersion(r.output);
            s.tooOld = !s.version.empty() && !versionAtLeast(s.version, t.minMajor, t.minMinor);
        }
        out.push_back(std::move(s));
    }
    return out;
}

std::string installCommand(const std::vector<Status>& statuses, const Distro& d) {
    if (d.manager.empty()) return {};
    std::string pkgs;
    for (const auto& s : statuses) {
        if (s.ok()) continue;
        const auto it = s.tool.packages.find(d.manager);
        if (it == s.tool.packages.end() || it->second.empty()) continue;
        if ((" " + pkgs + " ").find(" " + it->second + " ") == std::string::npos) pkgs += (pkgs.empty() ? "" : " ") + it->second;
    }
    if (pkgs.empty()) return {};
    if (d.manager == "dnf") return "sudo dnf install -y " + pkgs;
    if (d.manager == "apt") return "sudo apt install -y " + pkgs;
    if (d.manager == "pacman") return "sudo pacman -S --needed " + pkgs;
    if (d.manager == "zypper") return "sudo zypper install -y " + pkgs;
    return "sudo apk add " + pkgs;
}

// ---------------------------------------------------------------- managed downloads

static std::string machineArch() {
    utsname u{};
    if (::uname(&u) != 0) return "x86_64";
    return u.machine;
}

static const Source* sourceOf(std::string_view id) {
    for (const auto& s : cfg().sources) if (s.toolId == id) return &s;
    return nullptr;
}

bool canDownload(std::string_view id) {
    const Source* s = sourceOf(id);
    return s && !toolsRoot().empty() && std::ranges::contains(s->arches, machineArch());
}

std::optional<ReleaseInfo> parseReleaseJson(std::string_view json) {
    J root;
    JP p{json};
    if (!p.parse(root) || root.kind != J::Obj || root.at("tag_name").kind != J::Str) return std::nullopt;
    ReleaseInfo r;
    r.tag = root.at("tag_name").str;
    r.body = root.at("body").str;
    r.page = root.at("html_url").str;
    r.draft = root.at("draft").kind == J::Bool && root.at("draft").num != 0;
    r.prerelease = root.at("prerelease").kind == J::Bool && root.at("prerelease").num != 0;
    for (const J& a : root.at("assets").arr)
        r.files.push_back({a.at("name").str, a.at("browser_download_url").str, a.at("digest").str, static_cast<long long>(a.at("size").num)});
    return r;
}

std::optional<Asset> pickAsset(const Source& src, std::string_view releaseJson, std::string_view arch) {
    J root;
    JP p{releaseJson};
    if (!p.parse(root) || root.kind != J::Obj) return std::nullopt;
    for (const J& a : root.at("assets").arr) {
        const std::string name = a.at("name").str;
        if (!src.pick(name, std::string(arch))) continue;
        Asset out;
        out.name = name;
        out.url = a.at("browser_download_url").str;
        out.size = static_cast<long long>(a.at("size").num);
        out.tag = root.at("tag_name").str;
        const std::string digest = a.at("digest").str;
        if (digest.starts_with("sha256:")) out.sha256 = digest.substr(7);
        for (char& c : out.sha256) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (out.url.empty()) return std::nullopt;
        return out;
    }
    return std::nullopt;
}

namespace {

InstallResult fail(std::string msg) { InstallResult r; r.error = std::move(msg); return r; }

// Runs a command to completion; success means exit code 0.
bool run(std::vector<std::string> argv, std::string* out = nullptr, int timeoutMs = 120000) {
    ProcessOptions o;
    o.argv = std::move(argv);
    auto r = Process::runCapture(o, timeoutMs);
    if (out) *out = r.output;
    return r.error.empty() && !r.timedOut && r.exitCode == 0;
}

bool fetchText(const std::string& url, std::string& out) {
    return run({"curl", "-fsSL", "--retry", "2", "-H", "Accept: application/vnd.github+json", url}, &out, 60000) ||
           run({"wget", "-qO-", "--header=Accept: application/vnd.github+json", url}, &out, 60000);
}

bool fetchFile(const std::string& url, const fs::path& dest, Progress& p, long long expected) {
    std::atomic<bool> stop{false};
    std::thread poller([&] {   // the transfer blocks in the child process; watch the growing file for progress
        while (!stop) {
            std::error_code ec;
            const auto sz = fs::exists(dest, ec) ? fs::file_size(dest, ec) : 0;
            if (!ec) p.done = static_cast<long long>(sz);
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
        }
    });
    p.total = expected;
    const bool ok = run({"curl", "-fL", "--retry", "3", "-sS", "-o", dest.string(), url}, nullptr, 3'600'000) ||
                    run({"wget", "-q", "-O", dest.string(), url}, nullptr, 3'600'000);
    stop = true;
    poller.join();
    return ok;
}

bool extractZip(const fs::path& zip, const fs::path& dir) {
    return run({"unzip", "-q", "-o", zip.string(), "-d", dir.string()}, nullptr, 600000) ||
           run({"bsdtar", "-xf", zip.string(), "-C", dir.string()}, nullptr, 600000) ||
           run({"python3", "-m", "zipfile", "-e", zip.string(), dir.string()}, nullptr, 600000);
}

std::optional<fs::path> findFile(const fs::path& root, const std::string& name, bool inBin) {
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec) || it->path().filename() != name) continue;
        if (!inBin || it->path().parent_path().filename() == "bin") return it->path();
    }
    return std::nullopt;
}

}  // namespace

InstallResult install(std::string_view id, Progress& p) {
    if (!canDownload(id)) return fail("Downloads are not available for " + std::string(id) + " on this machine");
    const Source& src = *sourceOf(id);
    const std::string arch = machineArch();
    const fs::path root = toolsRoot();
    std::error_code ec;
    fs::create_directories(root / "bin", ec);
    if (ec) return fail("Cannot create " + root.string() + ": " + ec.message());

    p.setPhase("Looking up the latest release");
    std::string text;
    if (!fetchText("https://api.github.com/repos/" + src.repo + "/releases/latest", text)) return fail("Could not reach github.com (is curl or wget installed and the network up?)");
    auto asset = pickAsset(src, text, arch);
    if (!asset) return fail("No matching download found in the latest release");
    if (asset->sha256.size() != 64) return fail("The release publishes no SHA-256 checksum; refusing to install an unverified download");

    const fs::path work = root / ".download";
    fs::remove_all(work, ec);
    fs::create_directories(work, ec);
    const fs::path archive = work / asset->name;

    p.setPhase("Downloading " + asset->name);
    if (!fetchFile(asset->url, archive, p, asset->size)) { fs::remove_all(work, ec); return fail("Download failed"); }

    p.setPhase("Verifying checksum");
    std::string sum;
    if (!run({"sha256sum", archive.string()}, &sum) || sum.size() < 64) { fs::remove_all(work, ec); return fail("sha256sum is not available"); }
    if (sum.substr(0, 64) != asset->sha256) { fs::remove_all(work, ec); return fail("Checksum mismatch - the download was discarded"); }

    p.setPhase("Extracting");
    std::string version = asset->tag;
    if (const auto at = version.find('@'); at != std::string::npos) version = version.substr(at + 1);   // "tectonic@0.17.0"
    if (version.starts_with("v")) version = version.substr(1);
    const fs::path dest = root / std::string(id) / version;
    fs::remove_all(dest, ec);
    fs::create_directories(dest, ec);
    const bool tarball = asset->name.ends_with(".tar.gz") || asset->name.ends_with(".tgz");
    if (!(tarball ? run({"tar", "-xzf", archive.string(), "-C", dest.string()}, nullptr, 600000) : extractZip(archive, dest))) {
        fs::remove_all(dest, ec); fs::remove_all(work, ec);
        return fail(tarball ? "Could not extract the archive (is tar installed?)" : "Could not extract the archive (install unzip)");
    }
    fs::remove_all(work, ec);

    p.setPhase("Installing");
    std::vector<std::string> names = src.binaries.empty() ? std::vector<std::string>{std::string(id)} : src.binaries;
    for (const auto& n : names) {
        auto bin = findFile(dest, n, src.inBinDir);
        if (!bin) { fs::remove_all(dest, ec); return fail("The archive did not contain " + n); }
        fs::permissions(*bin, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
        const fs::path link = root / "bin" / n;
        fs::remove(link, ec);
        fs::create_symlink(fs::absolute(*bin), link, ec);
        if (ec) return fail("Cannot link " + n + ": " + ec.message());
    }

    std::string banner;
    const fs::path main = root / "bin" / std::string(id);
    if (!run({main.string(), "--version"}, &banner, 10000)) return fail("The downloaded program does not run on this system");
    for (const auto& e : fs::directory_iterator(root / std::string(id), ec))   // keep only the newest version
        if (e.path().filename() != version) fs::remove_all(e.path(), ec);
    InstallResult r;
    r.ok = true;
    r.version = parseVersion(banner);
    return r;
}


bool canInstallPackages() { return findExecutable("pkexec").has_value(); }

std::vector<std::string> packageCommand(const Status& s, const Distro& d) {
    const auto it = s.tool.packages.find(d.manager);
    if (it == s.tool.packages.end() || it->second.empty()) return {};
    std::vector<std::string> a;
    if (d.manager == "apt") a = {"apt-get", "install", "-y"};
    else if (d.manager == "dnf") a = {"dnf", "install", "-y"};
    else if (d.manager == "pacman") a = {"pacman", "-S", "--needed", "--noconfirm"};
    else if (d.manager == "zypper") a = {"zypper", "--non-interactive", "install"};
    else if (d.manager == "apk") a = {"apk", "add"};
    else return {};
    std::istringstream in(it->second);
    for (std::string w; in >> w;) a.push_back(w);
    return a;
}

InstallResult installPackages(const Status& s, const Distro& d, Progress& p) {
    auto cmd = packageCommand(s, d);
    if (cmd.empty()) return fail("No package is known for " + s.tool.name + " on this system");
    if (!canInstallPackages()) return fail("pkexec is not installed; use the install command with your own terminal");
    p.setPhase("Waiting for your password");
    ProcessOptions o;
    o.argv = {"pkexec"};
    o.argv.insert(o.argv.end(), cmd.begin(), cmd.end());
    o.mergeStderr = true;
    p.setPhase("Installing with " + d.manager);
    const auto r = Process::runCapture(o, 1'800'000);
    if (!r.error.empty()) return fail(r.error);
    if (r.exitCode == 126 || r.exitCode == 127) return fail("The password prompt was cancelled or is unavailable");
    if (r.exitCode != 0) {
        std::string tail = r.output;
        while (!tail.empty() && std::isspace(static_cast<unsigned char>(tail.back()))) tail.pop_back();
        if (const auto nl = tail.rfind('\n'); nl != std::string::npos) tail = tail.substr(nl + 1);
        return fail("The package manager failed: " + tail);
    }
    InstallResult out;
    out.ok = true;
    return out;
}

}  // namespace darksister::toolchain
