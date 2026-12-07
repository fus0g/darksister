// SPDX-License-Identifier: MIT
// darksister.x11 - a client for the X11 core protocol, spoken directly over the display's socket: no libxcb, no Xlib. It covers what a
// window with software rendering needs: the connection and its authentication, requests with replies, events, BIG-REQUESTS, windows,
// properties, atoms, images, cursors, selections and the keyboard mapping. The window backend (darksister.wayland's Window, when it runs on
// X11) is built on it. Everything is single threaded and blocking only while waiting for a reply or for events.
export module darksister.x11;
import std;

export namespace darksister::x11 {

using Id = std::uint32_t;

struct Visual {
    Id id = 0;
    std::uint8_t cls = 0;               // 4 = TrueColor, 5 = DirectColor
    std::uint32_t redMask = 0, greenMask = 0, blueMask = 0;
};
struct Depth {
    std::uint8_t depth = 0;
    std::vector<Visual> visuals;
};
struct PixmapFormat {
    std::uint8_t depth = 0, bitsPerPixel = 0, scanlinePad = 0;
};
struct Screen {
    Id root = 0, colormap = 0, whitePixel = 0, blackPixel = 0, rootVisual = 0;
    std::uint16_t widthPx = 0, heightPx = 0, widthMm = 0, heightMm = 0;
    std::uint8_t rootDepth = 0;
    std::vector<Depth> depths;
};
struct Setup {
    std::uint32_t resourceBase = 0, resourceMask = 0;
    std::uint8_t imageByteOrder = 0;    // 0: least significant byte first
    std::uint8_t minKeycode = 8, maxKeycode = 255;
    std::string vendor;
    std::vector<PixmapFormat> formats;
    std::vector<Screen> screens;
};

// One 32-byte event (or a longer generic one: the extra bytes follow in `extra`).
struct Event {
    std::array<std::uint8_t, 32> raw{};
    std::vector<std::uint8_t> extra;
    std::uint8_t type() const { return raw[0] & 0x7F; }
    bool synthetic() const { return (raw[0] & 0x80) != 0; }   // sent by another client (SendEvent)
    std::uint8_t u8(std::size_t at) const { return raw[at]; }
    std::uint16_t u16(std::size_t at) const { return static_cast<std::uint16_t>(raw[at] | raw[at + 1] << 8); }
    std::int16_t i16(std::size_t at) const { return static_cast<std::int16_t>(u16(at)); }
    std::uint32_t u32(std::size_t at) const { return static_cast<std::uint32_t>(u16(at)) | static_cast<std::uint32_t>(u16(at + 2)) << 16; }
};

// Event types (core protocol).
namespace ev {
inline constexpr std::uint8_t KeyPress = 2, KeyRelease = 3, ButtonPress = 4, ButtonRelease = 5, MotionNotify = 6, EnterNotify = 7,
    LeaveNotify = 8, FocusIn = 9, FocusOut = 10, Expose = 12, DestroyNotify = 17, UnmapNotify = 18, MapNotify = 19, ConfigureNotify = 22,
    PropertyNotify = 28, SelectionClear = 29, SelectionRequest = 30, SelectionNotify = 31, ClientMessage = 33, MappingNotify = 34;
}
// Event masks for CreateWindow / ChangeWindowAttributes.
namespace mask {
inline constexpr std::uint32_t KeyPress = 1, KeyRelease = 2, ButtonPress = 4, ButtonRelease = 8, EnterWindow = 16, LeaveWindow = 32, PointerMotion = 64,
    Exposure = 1u << 15, StructureNotify = 1u << 17, FocusChange = 1u << 21, PropertyChange = 1u << 22;
}

struct Error {
    std::uint8_t code = 0, majorOpcode = 0;
    std::uint16_t minorOpcode = 0;
    std::uint32_t badValue = 0;
    std::string text() const;
};

// The answer to a request that has one: the 32-byte reply header's data byte and bytes 8..31, then the extra bytes.
struct Reply {
    std::uint8_t data = 0;
    std::array<std::uint8_t, 32> head{};
    std::vector<std::uint8_t> extra;
    std::uint32_t u32(std::size_t at) const { return static_cast<std::uint32_t>(head[at]) | static_cast<std::uint32_t>(head[at + 1]) << 8 | static_cast<std::uint32_t>(head[at + 2]) << 16 | static_cast<std::uint32_t>(head[at + 3]) << 24; }
    std::uint16_t u16(std::size_t at) const { return static_cast<std::uint16_t>(head[at] | head[at + 1] << 8); }
};

struct WindowParams {
    std::uint8_t depth = 0;           // 0: copy the parent's
    Id parent = 0, visual = 0;        // visual 0: copy the parent's
    std::int16_t x = 0, y = 0;
    std::uint16_t width = 1, height = 1;
    std::uint32_t eventMask = 0;
    Id colormap = 0;                  // for a visual other than the root's
    bool borderPixel = false;         // set the (zero) border pixel: required when the depth differs from the parent's
    std::uint32_t backPixel = 0;
    bool overrideRedirect = false;
};

class Connection {
public:
    Connection() = default;
    Connection(Connection&&) noexcept;
    Connection& operator=(Connection&&) noexcept;
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    ~Connection();

    // Connects to `display` (":0", ":1.0", "unix:0"; empty: from the environment variable DISPLAY) and authenticates with the cookie of
    // $XAUTHORITY or ~/.Xauthority. Only local displays (a Unix socket) are supported.
    static std::expected<Connection, std::string> open(std::string_view display = {});

    int fd() const { return fd_; }
    const Setup& setup() const { return setup_; }
    const Screen& screen() const { return setup_.screens.front(); }
    bool bigRequests() const { return bigRequests_; }
    std::size_t maxRequestBytes() const { return maxRequestUnits_ * 4; }
    Id newId() { return setup_.resourceBase | (nextId_++ & setup_.resourceMask); }

    // ---- events
    // The next event, waiting at most `timeoutMs` (0: only what has arrived; -1: forever). nullopt on timeout or when the connection is gone.
    std::optional<Event> nextEvent(int timeoutMs);
    bool pendingEvents();                  // reads what is available without blocking; true when an event is queued
    const Event* peekEvent();              // the next event without taking it (after reading what has arrived); null when there is none
    // Takes the first event for which `match` is true, waiting up to `timeoutMs` for it; events that do not match stay queued, in order.
    std::optional<Event> waitEvent(const std::function<bool(const Event&)>& match, int timeoutMs);
    bool alive() const { return fd_ >= 0 && !dead_; }
    std::vector<Error> takeErrors() { return std::exchange(errors_, {}); }   // errors of requests that have no reply, as they arrive
    void flush();                          // writes what is buffered (requests are also written when the next one is sent)

    // ---- requests with a reply (they block until it arrives; events that come meanwhile are queued)
    std::expected<Id, std::string> internAtom(std::string_view name, bool onlyIfExists = false);
    std::expected<std::string, std::string> atomName(Id atom);
    struct Property { Id type = 0; std::uint8_t format = 0; std::uint32_t bytesAfter = 0; std::vector<std::uint8_t> data; };
    std::expected<Property, std::string> getProperty(Id window, Id property, Id type = 0, std::uint32_t offset = 0, std::uint32_t lengthUnits = 0x1FFFFFFF, bool del = false);
    struct Geometry { Id root = 0; std::int16_t x = 0, y = 0; std::uint16_t width = 0, height = 0; std::uint8_t depth = 0; };
    std::expected<Geometry, std::string> getGeometry(Id drawable);
    struct ExtensionInfo { bool present = false; std::uint8_t majorOpcode = 0, firstEvent = 0, firstError = 0; };
    std::expected<ExtensionInfo, std::string> queryExtension(std::string_view name);
    struct Pointer { std::int16_t rootX = 0, rootY = 0, winX = 0, winY = 0; std::uint16_t mask = 0; };
    std::expected<Pointer, std::string> queryPointer(Id window);
    // keysyms[(keycode - first) * perKeycode + i]
    struct KeyMap { std::uint8_t perKeycode = 0; std::uint8_t first = 0; std::vector<std::uint32_t> keysyms; };
    std::expected<KeyMap, std::string> keyboardMapping();
    std::expected<std::vector<std::uint8_t>, std::string> modifierMapping();   // 8 modifiers * keycodesPer bytes
    std::expected<Id, std::string> selectionOwner(Id selection);
    // The pixels of `drawable` (ZPixmap): data of the given rectangle as the server sends it.
    std::expected<std::vector<std::uint8_t>, std::string> getImage(Id drawable, std::int16_t x, std::int16_t y, std::uint16_t w, std::uint16_t h);

    // ---- requests without a reply
    void createWindow(Id window, const WindowParams& p);
    void changeWindowAttributes(Id window, std::uint32_t eventMask);
    void destroyWindow(Id window);
    void mapWindow(Id window);
    void unmapWindow(Id window);
    void configureWindow(Id window, std::optional<std::int32_t> x, std::optional<std::int32_t> y, std::optional<std::uint32_t> w, std::optional<std::uint32_t> h);
    void changeProperty(Id window, Id property, Id type, std::uint8_t format, std::span<const std::uint8_t> data);   // format 8, 16 or 32; data in the byte order of this machine (little endian)
    void deleteProperty(Id window, Id property);
    void createGC(Id gc, Id drawable);
    void freeGC(Id gc);
    void createPixmap(Id pixmap, Id drawable, std::uint8_t depth, std::uint16_t w, std::uint16_t h);
    void freePixmap(Id pixmap);
    // `data` is the rows of the image in ZPixmap format with the scanline padding of the depth's pixmap format. Sent in one request;
    // the caller keeps it below maxRequestBytes() (see putImageRows).
    void putImage(Id drawable, Id gc, std::uint16_t w, std::uint16_t h, std::int16_t dstX, std::int16_t dstY, std::uint8_t depth, std::span<const std::uint8_t> data);
    // The whole image in strips that fit a request: `rowBytes` per row, `rows` rows.
    void putImageRows(Id drawable, Id gc, std::uint16_t w, std::uint8_t depth, std::size_t rowBytes, std::uint16_t rows, std::span<const std::uint8_t> data);
    void openFont(Id font, std::string_view name);
    void createColormap(Id colormap, Id window, Id visual);   // for a window whose visual is not the root's
    void createGlyphCursor(Id cursor, Id sourceFont, std::uint16_t sourceChar, std::uint16_t maskChar);
    void freeCursor(Id cursor);
    void defineCursor(Id window, Id cursor);
    void setSelectionOwner(Id selection, Id owner, std::uint32_t time = 0);
    void convertSelection(Id requestor, Id selection, Id target, Id property, std::uint32_t time = 0);
    void sendEvent(Id destination, bool propagate, std::uint32_t eventMask, const std::array<std::uint8_t, 32>& event);
    // A ClientMessage (format 32) to `destination`, with `window` and `type` set and five data words.
    void sendClientMessage(Id destination, std::uint32_t eventMask, Id window, Id type, std::array<std::uint32_t, 5> data);
    void setInputFocus(Id window, std::uint32_t time = 0);
    void copyArea(Id src, Id dst, Id gc, std::int16_t sx, std::int16_t sy, std::int16_t dx, std::int16_t dy, std::uint16_t w, std::uint16_t h);

    // Raw access for extensions (MIT-SHM and the like): `opcode` is the extension's major opcode, `minor` the request in the data byte.
    std::uint32_t sendRaw(std::uint8_t opcode, std::uint8_t data, std::span<const std::uint8_t> payload);
    std::expected<Reply, std::string> callRaw(std::uint8_t opcode, std::uint8_t data, std::span<const std::uint8_t> payload);

private:
    struct Pending;
    std::uint32_t send(std::uint8_t opcode, std::uint8_t data, std::span<const std::uint8_t> payload);
    std::expected<Reply, std::string> call(std::uint8_t opcode, std::uint8_t data, std::span<const std::uint8_t> payload);
    bool readSome(int timeoutMs);          // one read into the input buffer; false on timeout or a closed connection
    void parse();                          // moves complete messages from the input buffer to the queues
    void writeAll(const std::uint8_t* p, std::size_t n);

    int fd_ = -1;
    bool dead_ = false, bigRequests_ = false;
    Setup setup_;
    std::uint32_t nextId_ = 1, sent_ = 0;
    std::size_t maxRequestUnits_ = 65535;
    std::vector<std::uint8_t> in_;
    std::deque<Event> events_;
    std::vector<Error> errors_;
    std::optional<Reply> replyFor_;        // the reply of the request being waited for
    std::optional<Error> errorFor_;
    std::uint32_t waitSeq_ = 0;
    bool waiting_ = false;
};

}  // namespace darksister::x11
