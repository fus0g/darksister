// SPDX-License-Identifier: MIT
// darksister.toolchain - finds the external programs an application drives, checks their versions, offers to download the ones
// that publish official Linux binaries on GitHub (SHA-256 verified, kept in the application's own data folder, nothing installed
// system-wide) and works out the package manager command for the rest. The application describes its tools once with configure().
//
// Lookup order: $<APP>_TOOLS_DIR/bin, <exe>/../libexec/<app>/bin, <exe>/tools/bin, ~/.local/share/<app>/tools/bin, then $PATH.
// init() puts the existing directories in front of $PATH so every child process sees the same programs.
export module darksister.toolchain;
import std;
import darksister.process;
import darksister.util;

export namespace darksister::toolchain {

enum class Need { Required, Recommended, Optional };

struct Tool {
    std::string id;                       // also the program name
    std::string name;                     // for display
    std::string purpose;                  // what it is used for
    int minMajor = 0, minMinor = 0;       // older versions are reported as "too old"
    Need need = Need::Recommended;
    std::string versionArg = "--version";
    // package names by manager ("dnf", "apt", "pacman", "zypper", "apk"); a missing entry means the manager has no such package
    std::map<std::string, std::string> packages;
};

// Where a tool can be downloaded from: the latest release of a GitHub repository.
struct Source {
    std::string toolId;
    std::string repo;                                                    // "owner/name"
    std::function<bool(const std::string& asset, const std::string& arch)> pick;   // arch: "x86_64" or "aarch64"
    std::vector<std::string> binaries;                                   // programs to link into <tools>/bin (default: the tool id)
    bool inBinDir = false;                                               // the program sits in a bin/ folder of the archive
    std::vector<std::string> arches = {"x86_64", "aarch64"};
};

struct Config {
    std::string app;                      // "syrax": names the folders and the environment variable
    std::vector<Tool> tools;
    std::vector<Source> sources;
};

struct Status {
    Tool tool;
    std::string path;                     // empty when not found
    std::string version;
    bool found = false, tooOld = false;
    bool bundled = false;                 // found in one of the application's tools folders rather than on the system PATH
    bool ok() const { return found && !tooOld; }
};

struct Distro {
    std::string id, name, manager;        // manager: "dnf", "apt", "pacman", "zypper", "apk" or "" when unknown
};

void configure(Config c);
const Config& config();

std::vector<std::string> toolDirs();
void init();                              // call once at start-up, after configure()
std::string toolsRoot();                  // the user-writable folder downloads go to
std::vector<Status> detect();             // blocking: runs `<tool> --version` for each

std::string parseVersion(std::string_view banner);
bool versionAtLeast(std::string_view version, int major, int minor);
Distro parseOsRelease(std::string_view text);
Distro distro();
std::string installCommand(const std::vector<Status>& statuses, const Distro& d);

bool canDownload(std::string_view toolId);

struct Asset { std::string name, url, sha256, tag; long long size = 0; };
std::optional<Asset> pickAsset(const Source& src, std::string_view releaseJson, std::string_view arch);

// A GitHub release document as plain data (what the update module needs). nullopt when it is not JSON or has no tag.
struct ReleaseInfo {
    struct File { std::string name, url, digest; long long size = 0; };
    std::string tag, body, page;
    bool draft = false, prerelease = false;
    std::vector<File> files;
};
std::optional<ReleaseInfo> parseReleaseJson(std::string_view json);

struct Progress {
    std::atomic<long long> done{0}, total{0};
    std::mutex mutex;
    std::string phase;
    void setPhase(std::string s) { std::lock_guard l(mutex); phase = std::move(s); }
    std::string getPhase() { std::lock_guard l(mutex); return phase; }
};
struct InstallResult { bool ok = false; std::string error, version; };

// Installing with the system's package manager through pkexec (a graphical password prompt, no terminal needed): for tools that
// have no official binary to download. packageCommand() is the argv without pkexec (empty when the manager or package is unknown).
bool canInstallPackages();                                   // pkexec is available
std::vector<std::string> packageCommand(const Status& s, const Distro& d);
InstallResult installPackages(const Status& s, const Distro& d, Progress& progress);

// Blocking (run it on a worker thread): looks up the latest release, downloads, verifies, extracts and links the tool.
InstallResult install(std::string_view toolId, Progress& progress);

}  // namespace darksister::toolchain
