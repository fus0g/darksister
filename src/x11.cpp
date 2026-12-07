// SPDX-License-Identifier: MIT
// x11 - implementation of module darksister.x11: the X11 core protocol over a Unix socket.
module;
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
module darksister.x11;
import std;

namespace darksister::x11 {

namespace {

using Bytes = std::vector<std::uint8_t>;

void put8(Bytes& b, std::uint32_t v) { b.push_back(static_cast<std::uint8_t>(v)); }
void put16(Bytes& b, std::uint32_t v) { put8(b, v); put8(b, v >> 8); }
void put32(Bytes& b, std::uint32_t v) { put16(b, v); put16(b, v >> 16); }
void pad4(Bytes& b) { while (b.size() % 4) b.push_back(0); }
void putStr(Bytes& b, std::string_view s) { b.insert(b.end(), s.begin(), s.end()); pad4(b); }
std::uint16_t get16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | p[1] << 8); }
std::uint32_t get32(const std::uint8_t* p) { return static_cast<std::uint32_t>(get16(p)) | static_cast<std::uint32_t>(get16(p + 2)) << 16; }

// ---- connecting

struct DisplayName { int number = 0; };

std::expected<DisplayName, std::string> parseDisplay(std::string_view d) {
    if (d.starts_with("unix:")) d.remove_prefix(4);   // "unix:0" is ":0"
    const auto colon = d.find(':');
    if (colon == std::string_view::npos) return std::unexpected("not a display name: " + std::string(d));
    if (colon != 0) return std::unexpected("only local X displays (a Unix socket) are supported: " + std::string(d));
    d.remove_prefix(1);
    const auto dot = d.find('.');
    if (dot != std::string_view::npos) d = d.substr(0, dot);
    DisplayName out;
    const auto r = std::from_chars(d.data(), d.data() + d.size(), out.number);
    if (r.ec != std::errc() || out.number < 0) return std::unexpected("not a display number: " + std::string(d));
    return out;
}

int connectTo(int display) {
    const std::string path = "/tmp/.X11-unix/X" + std::to_string(display);
    for (const bool abstract : {true, false}) {   // Linux X servers listen on both; the abstract one needs no file
        const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) return -1;
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        socklen_t len;
        if (abstract) { std::memcpy(a.sun_path + 1, path.data(), path.size()); len = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + 1 + path.size()); }
        else { std::memcpy(a.sun_path, path.data(), path.size()); len = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + path.size() + 1); }
        if (::connect(fd, reinterpret_cast<sockaddr*>(&a), len) == 0) return fd;
        ::close(fd);
    }
    return -1;
}

struct Cookie { std::string name, data; };

// The MIT-MAGIC-COOKIE-1 for display `number` from the Xauthority file ($XAUTHORITY, else ~/.Xauthority).
std::optional<Cookie> findCookie(int number) {
    std::string path;
    if (const char* x = std::getenv("XAUTHORITY"); x && *x) path = x;
    else if (const char* h = std::getenv("HOME"); h && *h) path = std::string(h) + "/.Xauthority";
    std::ifstream f(path, std::ios::binary);
    if (!f) return std::nullopt;
    const std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    char host[256] = {};
    ::gethostname(host, sizeof host - 1);
    const std::string num = std::to_string(number);
    std::optional<Cookie> wild;
    std::size_t at = 0;
    auto be16 = [&](std::size_t p) { return static_cast<std::size_t>(static_cast<unsigned char>(all[p]) << 8 | static_cast<unsigned char>(all[p + 1])); };
    while (at + 2 <= all.size()) {
        const std::size_t family = be16(at); at += 2;
        auto field = [&]() -> std::optional<std::string> {
            if (at + 2 > all.size()) return std::nullopt;
            const std::size_t n = be16(at); at += 2;
            if (at + n > all.size()) return std::nullopt;
            std::string s = all.substr(at, n); at += n;
            return s;
        };
        auto address = field(), number = field(), name = field(), data = field();
        if (!address || !number || !name || !data) break;
        if (*name != "MIT-MAGIC-COOKIE-1" || (!number->empty() && *number != num)) continue;
        if (family == 256 && *address == host) return Cookie{*name, *data};   // FamilyLocal, for this machine
        if (family == 65535 || family == 256) wild = Cookie{*name, *data};      // FamilyWild, or another host name for the same machine
    }
    return wild;
}

bool readExact(int fd, std::uint8_t* p, std::size_t n, int timeoutMs) {
    while (n) {
        pollfd pf{fd, POLLIN, 0};
        if (::poll(&pf, 1, timeoutMs) <= 0) return false;
        const ssize_t r = ::recv(fd, p, n, 0);
        if (r <= 0) return false;
        p += r; n -= static_cast<std::size_t>(r);
    }
    return true;
}

}  // namespace

std::string Error::text() const {
    static const char* names[] = {"", "Request", "Value", "Window", "Pixmap", "Atom", "Cursor", "Font", "Match", "Drawable", "Access", "Alloc",
                                  "Colormap", "GContext", "IDChoice", "Name", "Length", "Implementation"};
    return std::format("X error {} (bad value {:#x}) in request {}.{}", code < std::size(names) ? names[code] : "?", badValue, majorOpcode, minorOpcode);
}

Connection::Connection(Connection&& o) noexcept { *this = std::move(o); }
Connection& Connection::operator=(Connection&& o) noexcept {
    if (this != &o) {
        if (fd_ >= 0) ::close(fd_);
        fd_ = std::exchange(o.fd_, -1); dead_ = o.dead_; bigRequests_ = o.bigRequests_; setup_ = std::move(o.setup_);
        nextId_ = o.nextId_; sent_ = o.sent_; maxRequestUnits_ = o.maxRequestUnits_; in_ = std::move(o.in_); events_ = std::move(o.events_);
        errors_ = std::move(o.errors_); replyFor_ = std::move(o.replyFor_); errorFor_ = o.errorFor_; waitSeq_ = o.waitSeq_; waiting_ = o.waiting_;
    }
    return *this;
}
Connection::~Connection() { if (fd_ >= 0) ::close(fd_); }

std::expected<Connection, std::string> Connection::open(std::string_view display) {
    std::string name(display);
    if (name.empty()) { const char* d = std::getenv("DISPLAY"); if (!d || !*d) return std::unexpected("DISPLAY is not set"); name = d; }
    const auto parsed = parseDisplay(name);
    if (!parsed) return std::unexpected(parsed.error());
    Connection c;
    c.fd_ = connectTo(parsed->number);
    if (c.fd_ < 0) return std::unexpected("cannot connect to the X server " + name);
    // setup request: byte order, protocol 11.0, and the authorisation cookie if there is one
    const auto cookie = findCookie(parsed->number);
    Bytes req;
    put8(req, 'l'); put8(req, 0); put16(req, 11); put16(req, 0);
    put16(req, cookie ? static_cast<std::uint32_t>(cookie->name.size()) : 0); put16(req, cookie ? static_cast<std::uint32_t>(cookie->data.size()) : 0); put16(req, 0);
    if (cookie) { putStr(req, cookie->name); putStr(req, cookie->data); }
    if (::send(c.fd_, req.data(), req.size(), MSG_NOSIGNAL) != static_cast<ssize_t>(req.size())) return std::unexpected("cannot talk to the X server");
    std::uint8_t head[8];
    if (!readExact(c.fd_, head, 8, 5000)) return std::unexpected("the X server did not answer");
    Bytes body(static_cast<std::size_t>(get16(head + 6)) * 4);
    if (!readExact(c.fd_, body.data(), body.size(), 5000)) return std::unexpected("the X server's answer was cut short");
    if (head[0] != 1) return std::unexpected("the X server refused the connection: " + std::string(body.begin(), body.begin() + std::min<std::size_t>(body.size(), head[1])));
    const std::uint8_t* p = body.data();
    Setup& s = c.setup_;
    s.resourceBase = get32(p + 4); s.resourceMask = get32(p + 8);
    const std::size_t vendorLen = get16(p + 16);
    const std::size_t nScreens = p[20], nFormats = p[21];
    s.imageByteOrder = p[22];
    s.minKeycode = p[26]; s.maxKeycode = p[27];
    std::size_t at = 32;
    s.vendor.assign(reinterpret_cast<const char*>(p + at), vendorLen);
    at += (vendorLen + 3) & ~std::size_t{3};
    c.maxRequestUnits_ = get16(p + 18);
    for (std::size_t i = 0; i < nFormats; ++i, at += 8) s.formats.push_back({p[at], p[at + 1], p[at + 2]});
    for (std::size_t i = 0; i < nScreens; ++i) {
        Screen sc;
        sc.root = get32(p + at); sc.colormap = get32(p + at + 4); sc.whitePixel = get32(p + at + 8); sc.blackPixel = get32(p + at + 12);
        sc.widthPx = get16(p + at + 20); sc.heightPx = get16(p + at + 22); sc.widthMm = get16(p + at + 24); sc.heightMm = get16(p + at + 26);
        sc.rootVisual = get32(p + at + 32); sc.rootDepth = p[at + 38];
        const std::size_t nDepths = p[at + 39];
        at += 40;
        for (std::size_t d = 0; d < nDepths; ++d) {
            Depth dp;
            dp.depth = p[at];
            const std::size_t nVisuals = get16(p + at + 2);
            at += 8;
            for (std::size_t v = 0; v < nVisuals; ++v, at += 24)
                dp.visuals.push_back({get32(p + at), p[at + 4], get32(p + at + 8), get32(p + at + 12), get32(p + at + 16)});
            sc.depths.push_back(std::move(dp));
        }
        s.screens.push_back(std::move(sc));
    }
    if (s.screens.empty()) return std::unexpected("the X server has no screen");
    // BIG-REQUESTS lifts the 256 KiB limit on a request (a whole frame, an icon, a long selection)
    if (auto ext = c.queryExtension("BIG-REQUESTS"); ext && ext->present)
        if (auto r = c.callRaw(ext->majorOpcode, 0, {}); r) { c.maxRequestUnits_ = r->u32(8); c.bigRequests_ = true; }
    return c;
}

void Connection::writeAll(const std::uint8_t* p, std::size_t n) {
    while (n && !dead_) {
        pollfd pf{fd_, static_cast<short>(POLLIN | POLLOUT), 0};
        if (::poll(&pf, 1, 5000) <= 0) { dead_ = true; return; }
        if (pf.revents & (POLLERR | POLLHUP | POLLNVAL)) { dead_ = true; return; }
        if (pf.revents & POLLIN) {   // keep reading while writing: a server that is blocked sending us events would never read our request
            std::uint8_t buf[65536];
            const ssize_t r = ::recv(fd_, buf, sizeof buf, MSG_DONTWAIT);
            if (r > 0) in_.insert(in_.end(), buf, buf + r); else if (r == 0) { dead_ = true; return; }
        }
        if (pf.revents & POLLOUT) {
            const ssize_t w = ::send(fd_, p, n, MSG_NOSIGNAL | MSG_DONTWAIT);
            if (w > 0) { p += w; n -= static_cast<std::size_t>(w); }
            else if (w < 0 && errno != EAGAIN && errno != EINTR) { dead_ = true; return; }
        }
    }
}

std::uint32_t Connection::send(std::uint8_t opcode, std::uint8_t data, std::span<const std::uint8_t> payload) {
    if (dead_ || fd_ < 0) return 0;
    Bytes req;
    const std::size_t units = (4 + payload.size() + 3) / 4;
    req.reserve(8 + payload.size() + 4);
    put8(req, opcode); put8(req, data);
    if (units <= 65535) put16(req, static_cast<std::uint32_t>(units));
    else {
        if (!bigRequests_ || units + 1 > maxRequestUnits_) return 0;   // too large for this server: dropped
        put16(req, 0); put32(req, static_cast<std::uint32_t>(units + 1));
    }
    req.insert(req.end(), payload.begin(), payload.end());
    pad4(req);
    writeAll(req.data(), req.size());
    return ++sent_;
}

void Connection::flush() { /* every request is written when it is sent */ }

void Connection::parse() {
    std::size_t pos = 0;
    while (in_.size() - pos >= 32) {
        const std::uint8_t* m = &in_[pos];
        const std::uint8_t t = m[0];
        if (t == 1) {   // reply
            const std::size_t extra = static_cast<std::size_t>(get32(m + 4)) * 4;
            if (in_.size() - pos < 32 + extra) break;
            if (waiting_ && get16(m + 2) == (waitSeq_ & 0xFFFF)) {
                Reply r;
                r.data = m[1];
                std::memcpy(r.head.data(), m, 32);
                r.extra.assign(m + 32, m + 32 + extra);
                replyFor_ = std::move(r);
            }
            pos += 32 + extra;
        } else if (t == 0) {   // error
            Error e{m[1], m[10], get16(m + 8), get32(m + 4)};
            if (waiting_ && get16(m + 2) == (waitSeq_ & 0xFFFF)) errorFor_ = e; else errors_.push_back(e);
            pos += 32;
        } else {   // event
            std::size_t extra = 0;
            if ((t & 0x7F) == 35) extra = static_cast<std::size_t>(get32(m + 4)) * 4;   // GenericEvent
            if (in_.size() - pos < 32 + extra) break;
            Event e;
            std::memcpy(e.raw.data(), m, 32);
            e.extra.assign(m + 32, m + 32 + extra);
            events_.push_back(std::move(e));
            pos += 32 + extra;
        }
    }
    in_.erase(in_.begin(), in_.begin() + static_cast<std::ptrdiff_t>(pos));
}

bool Connection::readSome(int timeoutMs) {
    if (dead_ || fd_ < 0) return false;
    pollfd pf{fd_, POLLIN, 0};
    const int n = ::poll(&pf, 1, timeoutMs);
    if (n <= 0) return false;
    std::uint8_t buf[65536];
    const ssize_t r = ::recv(fd_, buf, sizeof buf, MSG_DONTWAIT);
    if (r > 0) { in_.insert(in_.end(), buf, buf + r); return true; }
    if (r == 0 || (errno != EAGAIN && errno != EINTR)) dead_ = true;
    return false;
}

bool Connection::pendingEvents() {
    while (readSome(0)) {}
    parse();
    return !events_.empty();
}

const Event* Connection::peekEvent() {
    while (readSome(0)) {}
    parse();
    return events_.empty() ? nullptr : &events_.front();
}

std::optional<Event> Connection::waitEvent(const std::function<bool(const Event&)>& match, int timeoutMs) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(std::max(timeoutMs, 0));
    while (true) {
        parse();
        for (auto it = events_.begin(); it != events_.end(); ++it)
            if (match(*it)) { Event e = std::move(*it); events_.erase(it); return e; }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0 || !alive()) return std::nullopt;
        readSome(static_cast<int>(left));
    }
}

std::optional<Event> Connection::nextEvent(int timeoutMs) {
    parse();
    if (events_.empty()) {
        if (!readSome(timeoutMs)) { parse(); if (events_.empty()) return std::nullopt; }
        while (readSome(0)) {}
        parse();
    }
    if (events_.empty()) return std::nullopt;
    Event e = std::move(events_.front());
    events_.pop_front();
    return e;
}

std::expected<Reply, std::string> Connection::call(std::uint8_t opcode, std::uint8_t data, std::span<const std::uint8_t> payload) {
    const std::uint32_t seq = send(opcode, data, payload);
    if (seq == 0) return std::unexpected("the request could not be sent");
    waiting_ = true; waitSeq_ = seq; replyFor_.reset(); errorFor_.reset();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (true) {
        parse();
        if (replyFor_ || errorFor_ || dead_) break;
        if (std::chrono::steady_clock::now() > deadline) break;
        readSome(500);
    }
    waiting_ = false;
    if (errorFor_) return std::unexpected(errorFor_->text());
    if (!replyFor_) return std::unexpected(dead_ ? "the connection to the X server was lost" : "the X server did not reply");
    return std::move(*replyFor_);
}

std::uint32_t Connection::sendRaw(std::uint8_t opcode, std::uint8_t data, std::span<const std::uint8_t> payload) { return send(opcode, data, payload); }
std::expected<Reply, std::string> Connection::callRaw(std::uint8_t opcode, std::uint8_t data, std::span<const std::uint8_t> payload) { return call(opcode, data, payload); }

// ---------------------------------------------------------------------------- requests with replies

std::expected<Id, std::string> Connection::internAtom(std::string_view name, bool onlyIfExists) {
    Bytes b; put16(b, static_cast<std::uint32_t>(name.size())); put16(b, 0); putStr(b, name);
    auto r = call(16, onlyIfExists ? 1 : 0, b);
    if (!r) return std::unexpected(r.error());
    return r->u32(8);
}

std::expected<std::string, std::string> Connection::atomName(Id atom) {
    Bytes b; put32(b, atom);
    auto r = call(17, 0, b);
    if (!r) return std::unexpected(r.error());
    return std::string(r->extra.begin(), r->extra.begin() + std::min<std::size_t>(r->extra.size(), r->u16(8)));
}

std::expected<Connection::Property, std::string> Connection::getProperty(Id window, Id property, Id type, std::uint32_t offset, std::uint32_t lengthUnits, bool del) {
    Bytes b; put32(b, window); put32(b, property); put32(b, type); put32(b, offset); put32(b, lengthUnits);
    auto r = call(20, del ? 1 : 0, b);
    if (!r) return std::unexpected(r.error());
    Property p;
    p.format = r->data; p.type = r->u32(8); p.bytesAfter = r->u32(12);
    const std::size_t bytes = static_cast<std::size_t>(r->u32(16)) * (p.format / 8);
    p.data.assign(r->extra.begin(), r->extra.begin() + std::min(bytes, r->extra.size()));
    return p;
}

std::expected<Connection::Geometry, std::string> Connection::getGeometry(Id drawable) {
    Bytes b; put32(b, drawable);
    auto r = call(14, 0, b);
    if (!r) return std::unexpected(r.error());
    return Geometry{r->u32(8), static_cast<std::int16_t>(r->u16(12)), static_cast<std::int16_t>(r->u16(14)), r->u16(16), r->u16(18), r->data};
}

std::expected<Connection::ExtensionInfo, std::string> Connection::queryExtension(std::string_view name) {
    Bytes b; put16(b, static_cast<std::uint32_t>(name.size())); put16(b, 0); putStr(b, name);
    auto r = call(98, 0, b);
    if (!r) return std::unexpected(r.error());
    return ExtensionInfo{r->head[8] != 0, r->head[9], r->head[10], r->head[11]};
}

std::expected<Connection::Pointer, std::string> Connection::queryPointer(Id window) {
    Bytes b; put32(b, window);
    auto r = call(38, 0, b);
    if (!r) return std::unexpected(r.error());
    return Pointer{static_cast<std::int16_t>(r->u16(16)), static_cast<std::int16_t>(r->u16(18)), static_cast<std::int16_t>(r->u16(20)), static_cast<std::int16_t>(r->u16(22)), r->u16(24)};
}

std::expected<Connection::KeyMap, std::string> Connection::keyboardMapping() {
    const std::uint8_t first = setup_.minKeycode, count = static_cast<std::uint8_t>(setup_.maxKeycode - setup_.minKeycode + 1);
    Bytes b; put8(b, first); put8(b, count); put16(b, 0);
    auto r = call(101, 0, b);
    if (!r) return std::unexpected(r.error());
    KeyMap km;
    km.perKeycode = r->data; km.first = first;
    for (std::size_t i = 0; i + 4 <= r->extra.size(); i += 4) km.keysyms.push_back(get32(&r->extra[i]));
    return km;
}

std::expected<std::vector<std::uint8_t>, std::string> Connection::modifierMapping() {
    auto r = call(119, 0, {});
    if (!r) return std::unexpected(r.error());
    return std::vector<std::uint8_t>(r->extra.begin(), r->extra.end());
}

std::expected<Id, std::string> Connection::selectionOwner(Id selection) {
    Bytes b; put32(b, selection);
    auto r = call(23, 0, b);
    if (!r) return std::unexpected(r.error());
    return r->u32(8);
}

std::expected<std::vector<std::uint8_t>, std::string> Connection::getImage(Id drawable, std::int16_t x, std::int16_t y, std::uint16_t w, std::uint16_t h) {
    Bytes b; put32(b, drawable); put16(b, static_cast<std::uint16_t>(x)); put16(b, static_cast<std::uint16_t>(y)); put16(b, w); put16(b, h); put32(b, 0xFFFFFFFF);
    auto r = call(73, 2, b);
    if (!r) return std::unexpected(r.error());
    return std::vector<std::uint8_t>(r->extra.begin(), r->extra.end());
}

// ---------------------------------------------------------------------------- requests without replies

void Connection::createWindow(Id window, const WindowParams& p) {
    Bytes b;
    put32(b, window); put32(b, p.parent ? p.parent : screen().root);
    put16(b, static_cast<std::uint16_t>(p.x)); put16(b, static_cast<std::uint16_t>(p.y)); put16(b, p.width); put16(b, p.height);
    put16(b, 0); put16(b, 1);   // border width 0, class InputOutput
    put32(b, p.visual);
    std::uint32_t valueMask = 0;
    Bytes values;   // (the values must follow the order of the mask's bits)
    if (p.backPixel) { valueMask |= 1u << 1; put32(values, p.backPixel); }
    if (p.borderPixel) { valueMask |= 1u << 3; put32(values, 0); }
    if (p.overrideRedirect) { valueMask |= 1u << 9; put32(values, 1); }
    if (p.eventMask) { valueMask |= 1u << 11; put32(values, p.eventMask); }
    if (p.colormap) { valueMask |= 1u << 13; put32(values, p.colormap); }
    put32(b, valueMask);
    b.insert(b.end(), values.begin(), values.end());
    send(1, p.depth, b);
}

void Connection::createColormap(Id colormap, Id window, Id visual) { Bytes b; put32(b, colormap); put32(b, window); put32(b, visual); send(78, 0, b); }

void Connection::changeWindowAttributes(Id window, std::uint32_t eventMask) {
    Bytes b; put32(b, window); put32(b, 1u << 11); put32(b, eventMask);
    send(2, 0, b);
}

void Connection::destroyWindow(Id window) { Bytes b; put32(b, window); send(4, 0, b); }
void Connection::mapWindow(Id window) { Bytes b; put32(b, window); send(8, 0, b); }
void Connection::unmapWindow(Id window) { Bytes b; put32(b, window); send(10, 0, b); }

void Connection::configureWindow(Id window, std::optional<std::int32_t> x, std::optional<std::int32_t> y, std::optional<std::uint32_t> w, std::optional<std::uint32_t> h) {
    Bytes b, values;
    std::uint32_t m = 0;
    if (x) { m |= 1; put32(values, static_cast<std::uint32_t>(*x)); }
    if (y) { m |= 2; put32(values, static_cast<std::uint32_t>(*y)); }
    if (w) { m |= 4; put32(values, *w); }
    if (h) { m |= 8; put32(values, *h); }
    put32(b, window); put16(b, m); put16(b, 0);
    b.insert(b.end(), values.begin(), values.end());
    send(12, 0, b);
}

void Connection::changeProperty(Id window, Id property, Id type, std::uint8_t format, std::span<const std::uint8_t> data) {
    Bytes b;
    put32(b, window); put32(b, property); put32(b, type);
    put8(b, format); put8(b, 0); put16(b, 0);
    put32(b, static_cast<std::uint32_t>(data.size() / (format / 8)));
    b.insert(b.end(), data.begin(), data.end());
    pad4(b);
    send(18, 0, b);
}

void Connection::deleteProperty(Id window, Id property) { Bytes b; put32(b, window); put32(b, property); send(19, 0, b); }
void Connection::createGC(Id gc, Id drawable) { Bytes b; put32(b, gc); put32(b, drawable); put32(b, 0); send(55, 0, b); }
void Connection::freeGC(Id gc) { Bytes b; put32(b, gc); send(60, 0, b); }
void Connection::createPixmap(Id pixmap, Id drawable, std::uint8_t depth, std::uint16_t w, std::uint16_t h) { Bytes b; put32(b, pixmap); put32(b, drawable); put16(b, w); put16(b, h); send(53, depth, b); }
void Connection::freePixmap(Id pixmap) { Bytes b; put32(b, pixmap); send(54, 0, b); }

void Connection::putImage(Id drawable, Id gc, std::uint16_t w, std::uint16_t h, std::int16_t dstX, std::int16_t dstY, std::uint8_t depth, std::span<const std::uint8_t> data) {
    Bytes b;
    put32(b, drawable); put32(b, gc); put16(b, w); put16(b, h);
    put16(b, static_cast<std::uint16_t>(dstX)); put16(b, static_cast<std::uint16_t>(dstY));
    put8(b, 0); put8(b, depth); put16(b, 0);
    b.insert(b.end(), data.begin(), data.end());
    pad4(b);
    send(72, 2, b);
}

void Connection::putImageRows(Id drawable, Id gc, std::uint16_t w, std::uint8_t depth, std::size_t rowBytes, std::uint16_t rows, std::span<const std::uint8_t> data) {
    const std::size_t budget = maxRequestBytes() - 64;   // what a request may carry besides its 24 header bytes
    const std::size_t perStrip = std::max<std::size_t>(1, budget / std::max<std::size_t>(rowBytes, 1));
    for (std::size_t y = 0; y < rows; y += perStrip) {
        const std::size_t n = std::min<std::size_t>(perStrip, rows - y);
        putImage(drawable, gc, w, static_cast<std::uint16_t>(n), 0, static_cast<std::int16_t>(y), depth, data.subspan(y * rowBytes, n * rowBytes));
    }
}

void Connection::openFont(Id font, std::string_view name) { Bytes b; put32(b, font); put16(b, static_cast<std::uint32_t>(name.size())); put16(b, 0); putStr(b, name); send(45, 0, b); }

void Connection::createGlyphCursor(Id cursor, Id sourceFont, std::uint16_t sourceChar, std::uint16_t maskChar) {
    Bytes b;
    put32(b, cursor); put32(b, sourceFont); put32(b, sourceFont); put16(b, sourceChar); put16(b, maskChar);
    for (int i = 0; i < 3; ++i) put16(b, 0);        // foreground black
    for (int i = 0; i < 3; ++i) put16(b, 0xFFFF);   // background white
    send(94, 0, b);
}

void Connection::freeCursor(Id cursor) { Bytes b; put32(b, cursor); send(95, 0, b); }

void Connection::defineCursor(Id window, Id cursor) { Bytes b; put32(b, window); put32(b, 1u << 14); put32(b, cursor); send(2, 0, b); }

void Connection::setSelectionOwner(Id selection, Id owner, std::uint32_t time) { Bytes b; put32(b, owner); put32(b, selection); put32(b, time); send(22, 0, b); }
void Connection::convertSelection(Id requestor, Id selection, Id target, Id property, std::uint32_t time) { Bytes b; put32(b, requestor); put32(b, selection); put32(b, target); put32(b, property); put32(b, time); send(24, 0, b); }

void Connection::sendEvent(Id destination, bool propagate, std::uint32_t eventMask, const std::array<std::uint8_t, 32>& event) {
    Bytes b; put32(b, destination); put32(b, eventMask);
    b.insert(b.end(), event.begin(), event.end());
    send(25, propagate ? 1 : 0, b);
}

void Connection::sendClientMessage(Id destination, std::uint32_t eventMask, Id window, Id type, std::array<std::uint32_t, 5> data) {
    Bytes e; put8(e, ev::ClientMessage); put8(e, 32); put16(e, 0); put32(e, window); put32(e, type);
    for (std::uint32_t v : data) put32(e, v);
    std::array<std::uint8_t, 32> raw{};
    std::copy(e.begin(), e.end(), raw.begin());
    sendEvent(destination, false, eventMask, raw);
}

void Connection::setInputFocus(Id window, std::uint32_t time) { Bytes b; put32(b, window); put32(b, time); send(42, 2, b); }

void Connection::copyArea(Id src, Id dst, Id gc, std::int16_t sx, std::int16_t sy, std::int16_t dx, std::int16_t dy, std::uint16_t w, std::uint16_t h) {
    Bytes b; put32(b, src); put32(b, dst); put32(b, gc);
    put16(b, static_cast<std::uint16_t>(sx)); put16(b, static_cast<std::uint16_t>(sy)); put16(b, static_cast<std::uint16_t>(dx)); put16(b, static_cast<std::uint16_t>(dy));
    put16(b, w); put16(b, h);
    send(62, 0, b);
}

}  // namespace darksister::x11
