// SPDX-License-Identifier: MIT
// Tests for darksister.update: versions, how a copy was installed, the release document, file names, install commands, checksums.
import std;
import darksister.update;
import darksister.toolchain;
import darksister.util;
#include "check.hpp"

// ---- update service
void runUpdateTests() {
    namespace up = darksister::update;
    darksister::update::configure({.name = "Syrax", .id = "syrax", .repo = "fus0g/syrax", .package = "syrax", .appImage = "Syrax",
                                   .flatpakId = "io.github.fus0g.syrax", .envPrefix = "SYRAX", .gentooDir = "/opt/syrax/", .gentooPackage = "app-text/syrax", .guixPackage = "syrax"});
    namespace fs = std::filesystem;
    // a repository renamed only in its capitals stays the same repository
    CHECK(up::allowedUrl("https://github.com/fus0g/Syrax/releases/download/v1.0.0/x.deb", ""));
    CHECK(up::allowedUrl("https://github.com/fus0g/syrax/releases/download/v1.0.0/x.deb", ""));
    CHECK(!up::allowedUrl("https://github.com/fus0g/syrax-other/releases/download/v1.0.0/x.deb", ""));
    // versions
    CHECK(up::parseVersion("v0.18.0").valid && up::parseVersion("0.18.0+3f2a1bc").valid && up::parseVersion("0.19.0-rc1").pre);
    CHECK(!up::parseVersion("").valid && !up::parseVersion("abc").valid && !up::parseVersion("1").valid && !up::parseVersion("1.2.3x").valid);
    CHECK(up::isNewer("0.19.0", "0.18.0") && up::isNewer("v0.18.1", "0.18.0") && up::isNewer("1.0.0", "0.99.9") && up::isNewer("0.10.0", "0.9.9"));
    CHECK(!up::isNewer("0.18.0", "0.18.0") && !up::isNewer("0.18.0", "0.18.0+3f2a1bc") && !up::isNewer("0.17.9", "0.18.0") && !up::isNewer("junk", "0.18.0"));
    CHECK(up::isNewer("0.19.0", "0.19.0-rc1") && !up::isNewer("0.19.0-rc1", "0.19.0"));

    // detecting how a copy was installed
    const std::string fedora = "NAME=\"Fedora Linux\"\nID=fedora\nPRETTY_NAME=\"Fedora Linux 45 (Workstation Edition)\"\n";
    const std::string suse = "ID=\"opensuse-tumbleweed\"\nID_LIKE=\"opensuse suse\"\nPRETTY_NAME=\"openSUSE Tumbleweed\"\n";
    const std::string ubuntu = "ID=ubuntu\nID_LIKE=debian\nPRETTY_NAME=\"Ubuntu 24.04.3 LTS\"\n";
    auto env = [](std::string exe, std::string marker, std::string os = {}) {
        up::Environment e; e.exe = std::move(exe); e.marker = std::move(marker); e.osRelease = std::move(os); return e;
    };
    {
        auto i = up::detect(env("/usr/bin/syrax", "rpm\n", fedora));
        CHECK(i.format == up::Format::Rpm && i.manager == "dnf" && i.selfUpdate && i.distro == "Fedora Linux 45" && i.prefix == "/usr");
        CHECK(up::detect(env("/usr/bin/syrax", "rpm", suse)).manager == "zypper");
        CHECK(up::detect(env("/usr/bin/syrax", "rpm", ubuntu)).manager == "rpm");
        CHECK(up::detect(env("/usr/bin/syrax", "deb", ubuntu)).manager == "apt");
        CHECK(up::detect(env("/usr/bin/syrax", "arch")).manager == "pacman" && up::detect(env("/usr/bin/syrax", "void")).manager == "xbps");
        auto t = env("/home/u/.local/bin/syrax", "tar"); t.prefixWritable = true;
        auto ti = up::detect(t);
        CHECK(ti.format == up::Format::Tar && ti.writable && ti.selfUpdate && ti.prefix == "/home/u/.local");
        CHECK(!up::detect(env("/opt/x/bin/syrax", "run")).writable);
        auto a = env("/tmp/.mount_Syrax/usr/bin/syrax", "appimage"); a.appimage = "/home/u/Apps/Syrax.AppImage"; a.appimageDirWritable = true;
        auto ai = up::detect(a);
        CHECK(ai.format == up::Format::AppImage && ai.appimage == "/home/u/Apps/Syrax.AppImage" && ai.writable && ai.selfUpdate);
        CHECK(up::detect(env("/snap/syrax/12/usr/bin/syrax", "")).format == up::Format::Snap);
        auto fu = up::detect(env("/home/u/.local/share/flatpak/app/io.github.fus0g.syrax/current/active/files/bin/syrax", "flatpak"));
        CHECK(fu.format == up::Format::Flatpak && !fu.systemFlatpak);
        CHECK(up::detect(env("/var/lib/flatpak/app/io.github.fus0g.syrax/current/active/files/bin/syrax", "")).systemFlatpak);
        for (auto path : {"/nix/store/abc-syrax/bin/syrax", "/gnu/store/abc-syrax/bin/syrax", "/opt/syrax/bin/syrax"}) {
            auto m = up::detect(env(path, "tar"));   // the path wins over a marker the tarball brought along
            CHECK(m.format == up::Format::Managed && !m.selfUpdate && !m.note.empty());
        }
        // a package installed inside a container (toolbox, distrobox, a CI job) is updated by that container's package manager;
        // only Syrax's own container image says "container" in its marker
        CHECK(up::detect(env("/usr/bin/syrax", "deb")).format == up::Format::Deb);
        auto c = up::detect(env("/usr/bin/syrax", "container"));
        CHECK(c.format == up::Format::Container && !c.selfUpdate && !c.note.empty());
        auto b = env("/home/u/ide/build/app/syrax", ""); b.buildTree = true;
        CHECK(up::detect(b).format == up::Format::Source && !up::detect(b).selfUpdate);
        auto un = up::detect(env("/usr/bin/syrax", ""));
        CHECK(un.format == up::Format::Unknown && !un.selfUpdate && !un.note.empty());
        CHECK(up::formatFromId("appimage") == up::Format::AppImage && up::formatFromId("nonsense") == up::Format::Unknown && up::formatId(up::Format::Slackware) == "slackware");
    }

    // the release GitHub sends
    const std::string json = R"({"tag_name":"v0.19.0","draft":false,"prerelease":false,"html_url":"https://github.com/fus0g/syrax/releases/tag/v0.19.0",
        "body":"### Added\n- **Update checks**: Syrax now tells you when a newer version exists. It never installs anything on its own.\n- A second `thing`\n### Fixed\n- Third item that is rather long and goes on and on without any sentence break so that it has to be cut at a word somewhere\n---\n**Install:** see the README",
        "assets":[{"name":"syrax-0.19.0-1.x86_64.rpm","browser_download_url":"https://github.com/fus0g/syrax/releases/download/v0.19.0/syrax-0.19.0-1.x86_64.rpm","size":12345,"digest":"sha256:ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef0123456789"},
                  {"name":"Syrax-0.19.0-x86_64.AppImage","browser_download_url":"https://github.com/fus0g/syrax/releases/download/v0.19.0/Syrax-0.19.0-x86_64.AppImage","size":99},
                  {"name":"SHA256SUMS","browser_download_url":"https://github.com/fus0g/syrax/releases/download/v0.19.0/SHA256SUMS","size":5}]})";
    auto rel = up::parseRelease(json);
    CHECK(rel && rel->version == "0.19.0" && rel->tag == "v0.19.0" && rel->assets.size() == 3 && rel->page.ends_with("v0.19.0"));
    CHECK(rel && rel->assets[0].sha256 == "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789" && rel->assets[1].sha256.empty());
    CHECK(!up::parseRelease("{ nonsense") && !up::parseRelease("{\"tag_name\":\"v0.19.0\",\"prerelease\":true}") && !up::parseRelease("{\"tag_name\":\"v0.19.0\",\"draft\":true}") && !up::parseRelease("{\"tag_name\":\"nightly\"}"));
    const auto notes = up::noteLines(rel->notes);
    CHECK(notes.size() == 3 && notes[0] == "Update checks" && notes[1] == "A second thing" && notes[2].ends_with("...") && notes[2].size() <= 96);
    CHECK(up::noteLines(rel->notes, 2).size() == 2);
    // which file belongs to which format
    CHECK(up::pickAsset(*rel, up::Format::Rpm) && up::pickAsset(*rel, up::Format::Rpm)->size == 12345);
    CHECK(up::pickAsset(*rel, up::Format::AppImage) && !up::pickAsset(*rel, up::Format::Deb) && !up::pickAsset(*rel, up::Format::Managed) && !up::pickAsset(*rel, up::Format::Rpm, "aarch64"));
    CHECK(up::assetName(up::Format::Deb, "1.2.3") == "syrax_1.2.3-1_amd64.deb" && up::assetName(up::Format::Arch, "1.2.3") == "syrax-1.2.3-1-x86_64.pkg.tar.zst");
    CHECK(up::assetName(up::Format::Run, "1.2.3") == up::assetName(up::Format::Tar, "1.2.3") && up::assetName(up::Format::Void, "1.2.3") == "syrax-1.2.3_1.x86_64.xbps");
    CHECK(up::assetName(up::Format::Snap, "1.2.3") == "syrax_1.2.3_amd64.snap" && up::assetName(up::Format::Slackware, "1.2.3") == "syrax-1.2.3-x86_64-1_syrax.txz");
    // where downloads may come from
    CHECK(up::allowedUrl("https://github.com/fus0g/syrax/releases/download/v1/x") && !up::allowedUrl("https://github.com/someone/else/releases/download/v1/x") && !up::allowedUrl("https://evil.example/fus0g/syrax/"));
    CHECK(!up::allowedUrl("http://127.0.0.1:8123/x") && up::allowedUrl("http://127.0.0.1:8123/x", "http://127.0.0.1:8123/latest.json") && !up::allowedUrl("http://127.0.0.1:9/x", "http://127.0.0.1:8123/latest.json"));
    CHECK(up::download({"x", "https://github.com/fus0g/syrax/x", "", 1}, *std::make_unique<darksister::toolchain::Progress>()).error.find("no SHA-256") != std::string::npos);   // no checksum: refused

    // the install commands
    auto planOf = [](std::string exe, std::string marker, std::string os, bool writable = false) {
        up::Environment e; e.exe = std::move(exe); e.marker = std::move(marker); e.osRelease = std::move(os); e.prefixWritable = writable;
        return up::plan(up::detect(e), "/tmp/f", "1.0.0");
    };
    CHECK(planOf("/usr/bin/syrax", "deb", ubuntu).at(0).argv == (std::vector<std::string>{"apt-get", "install", "-y", "/tmp/f"}) && planOf("/usr/bin/syrax", "deb", ubuntu).at(0).root);
    CHECK(planOf("/usr/bin/syrax", "rpm", fedora).at(0).argv.at(0) == "dnf" && planOf("/usr/bin/syrax", "rpm", suse).at(0).argv.at(0) == "zypper");
    CHECK(planOf("/usr/bin/syrax", "arch", "").at(0).argv.at(0) == "pacman" && planOf("/usr/bin/syrax", "slackware", "").at(0).argv.at(0) == "upgradepkg");
    CHECK(planOf("/usr/bin/syrax", "void", "").at(0).argv.at(0) == "sh" && planOf("/usr/bin/syrax", "void", "").at(0).root);
    CHECK(planOf("/snap/syrax/1/usr/bin/syrax", "", "").at(0).argv.at(1) == "install");
    CHECK(!planOf("/home/u/.local/share/flatpak/app/io.github.fus0g.syrax/current/active/files/bin/syrax", "", "").at(0).root);
    CHECK(planOf("/var/lib/flatpak/app/io.github.fus0g.syrax/current/active/files/bin/syrax", "", "").at(0).root);
    CHECK(!planOf("/home/u/.local/bin/syrax", "tar", "", true).at(0).root && planOf("/opt/x/bin/syrax", "run", "", false).at(0).root);
    CHECK(planOf("/home/u/.local/bin/syrax", "tar", "", true).at(0).argv.back() == "/home/u/.local");
    CHECK(planOf("/nix/store/x/bin/syrax", "", "").empty() && planOf("/usr/bin/syrax", "", "").empty());
    {
        up::Environment e; e.exe = "/usr/bin/syrax"; e.marker = "rpm"; e.osRelease = fedora;
        const std::string line = up::shellCommand(up::plan(up::detect(e), "/tmp/my file.rpm", "1.0.0"));
        CHECK(line == "sudo dnf install -y '/tmp/my file.rpm'");
        up::Environment a; a.exe = "/tmp/m/usr/bin/syrax"; a.appimage = "/x/Syrax.AppImage";
        CHECK(up::restartProgram(up::detect(a)) == "/x/Syrax.AppImage" && up::restartProgram(up::detect(e)) == "/usr/bin/syrax");
    }
    // checksums
    const auto dir = fs::temp_directory_path() / "syrax_update_test";
    fs::create_directories(dir);
    { std::ofstream(dir / "abc.txt", std::ios::binary) << "abc"; }
    CHECK(up::sha256File(dir / "abc.txt") == std::optional<std::string>("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    CHECK(!up::sha256File(dir / "missing"));
    // replacing an AppImage in place keeps the old one
    {
        const auto img = dir / "Syrax.AppImage", fresh = dir / "new.AppImage";
        { std::ofstream(img) << "old"; std::ofstream(fresh) << "new"; }
        up::Environment e; e.exe = "/tmp/m/usr/bin/syrax"; e.appimage = img.string(); e.appimageDirWritable = true;
        auto r = up::apply(up::detect(e), fresh, "1.0.0", up::Elevation::Direct);
        CHECK(r.ok && darksister::readFile(img).value_or("") == "new" && darksister::readFile(dir / "Syrax.AppImage.old").value_or("") == "old" && !fs::exists(dir / "Syrax.AppImage.new"));
        e.appimage = (dir / "nothing.AppImage").string();
        CHECK(!up::apply(up::detect(e), fresh, "1.0.0", up::Elevation::Direct).ok);
    }
    fs::remove_all(dir);
}
