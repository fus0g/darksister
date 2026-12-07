// SPDX-License-Identifier: MIT
// darksister.vulkan — the renderer.
//
// One graphics pipeline draws everything: a single instanced triangle strip per quad,
// sampling an R8 coverage atlas (glyphs, plus a solid white block for rectangles).
// Vulkan 1.3 dynamic rendering + synchronization2, FIFO presentation on a Wayland surface.
module;
#define VK_USE_PLATFORM_WAYLAND_KHR
#include <vulkan/vulkan.h>
#include <wayland-client.h>
export module darksister.vulkan;
import std;
import darksister.util;
import darksister.draw;
import darksister.font;
import darksister.image;
import darksister.raster;
import darksister.damage;
import darksister.geometry;

namespace darksister {

// Module-linkage (not exported) helpers.
inline constexpr std::uint32_t kVertSpv[] = {
#include "quad.vert.inc"
};
inline constexpr std::uint32_t kFragSpv[] = {
#include "quad.frag.inc"
};

inline constexpr std::uint32_t kGlassSpv[] = {
#include "glass.frag.inc"
};

inline constexpr int kFramesInFlight = 2;
inline constexpr std::size_t kMaxInstances = 1u << 17;

struct VkFailure : std::runtime_error {
    explicit VkFailure(const std::string& m, VkResult r = VK_ERROR_UNKNOWN) : std::runtime_error(m), result(r) {}
    VkResult result;
};

const char* resultName(VkResult r);

inline void check(VkResult r, const char* what) {
    if (r != VK_SUCCESS) throw VkFailure(std::string(what) + " failed: " + resultName(r), r);
}

}  // namespace darksister

export namespace darksister {

enum class RenderStatus { Presented, Skipped, Failed };

// Whether the CPU renderer may be used. Auto: only when Vulkan cannot start (no driver, no suitable GPU, a virtual machine)
// and a presenter has been set (see Renderer::setSoftwarePresenter). Always: never try Vulkan. Never: Vulkan or an error.
enum class SoftwareMode { Auto, Never, Always };

// What a program may ask of the renderer. Set it before init(); the library reads no environment variables itself.
struct RendererConfig {
    std::string appName = "darksister";   // reported to the Vulkan driver
    bool validation = false;              // enable VK_LAYER_KHRONOS_validation when it is installed
    int gpu = -1;                         // index of the physical device to use (-1: the best one)
    bool opaque = false;                  // never ask the compositor for a translucent window
    bool simulateDeviceLoss = false;      // debugging: lose the device every few frames, to exercise the recovery
    SoftwareMode software = SoftwareMode::Auto;
};

class Renderer {
public:
    Renderer() = default;
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    ~Renderer() { destroy(); }

    void configure(const RendererConfig& config) { cfg_ = config; noAlpha_ = config.opaque; }

    // How a frame reaches the screen when the CPU renderer is in use (it has no swapchain): pass Window::presentPixels. Without it
    // the CPU renderer cannot be used and init() fails when Vulkan does.
    using Presenter = std::function<bool(std::span<const std::uint8_t> rgba, int width, int height)>;
    // The same, told what changed since the last frame that was shown (physical pixels; empty: nothing): Window::presentPixels with a
    // damage list. Only that part of `rgba` differs from what the presenter got before, so it may copy and send just that.
    using DamagePresenter = std::function<bool(std::span<const std::uint8_t> rgba, int width, int height, std::span<const IRect> damage)>;
    void setSoftwarePresenter(DamagePresenter presenter, bool supportsAlpha = true) { presentD_ = std::move(presenter); present_ = [this](std::span<const std::uint8_t> px, int w, int h) { return presentD_(px, w, h, std::array<IRect, 1>{IRect{0, 0, w, h}}); }; presentAlpha_ = supportsAlpha; }
    // Forget what the last frame looked like: the next frame is drawn and sent whole (the window was exposed, the pixels were lost).
    void invalidate() { damage_.invalidate(); pendingFull_ = true; }
    // What the last frame changed (CPU renderer): for tests and for programs that want to know.
    const Damage& lastDamage() const { return lastDamage_; }
    // `supportsAlpha`: whether what the presenter shows can be translucent (Window::supportsAlpha()). An X11 window cannot: then the
    // frames are drawn opaque, because pixels premultiplied by an alpha the window ignores would come out too dark.
    void setSoftwarePresenter(Presenter presenter, bool supportsAlpha = true) { present_ = std::move(presenter); presentD_ = {}; presentAlpha_ = supportsAlpha; }
    bool software() const { return soft_; }   // true when frames are drawn on the CPU

    // `wlDisplay` / `wlSurface` are the wl_display* and wl_surface* of the window.
    std::expected<void, std::string> init(void* wlDisplay, void* wlSurface);
    // The same for an X11 window (its id, from X11Window::windowId()). The Vulkan driver needs an xcb connection for the window;
    // it is opened here with libxcb, loaded at run time (dlopen), so nothing links against it: when libxcb or the driver's X11
    // support is missing the CPU renderer takes over, like on any other Vulkan failure.
    std::expected<void, std::string> initX11(std::uint32_t window);

    // Size of the drawable in physical pixels.
    void setExtent(std::uint32_t w, std::uint32_t h) {
        if (w != reqW_ || h != reqH_) { reqW_ = w; reqH_ = h; swapDirty_ = true; }
    }

    const std::string& deviceName() const { return deviceName_; }
    // The next presented frame is also written to `path` as a PNG.
    void requestScreenshot(std::string path) { shotPath_ = std::move(path); shotDone_ = false; }
    bool screenshotDone() const { return shotDone_; }
    // True when the swapchain can carry per-pixel alpha (the compositor blends / blurs it with what is behind).
    bool translucent();

    RenderStatus render(const DrawList& dl, FontAtlas& font, Color clear);

    // The colour picture atlas (Markdown preview images). Its GPU texture is created on first use and released when the
    // atlas is empty again; the renderer keeps it in sync and re-uploads it after a device rebuild.
    void setPictures(ImageAtlas* atlas) { pics_ = atlas; }

    // Tears everything down and builds it again (device or surface lost, e.g. after suspend/resume).
    bool rebuild();

private:
    struct Frame {
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        VkSemaphore imageAvailable = VK_NULL_HANDLE;
        VkBuffer instances = VK_NULL_HANDLE;
        VkDeviceMemory instancesMem = VK_NULL_HANDLE;
        void* instancesMap = nullptr;
        VkBuffer staging = VK_NULL_HANDLE;
        VkDeviceMemory stagingMem = VK_NULL_HANDLE;
        void* stagingMap = nullptr;
    };

    // ------------------------------------------------------------ setup

    void createInstance();

    void createSurface(wl_surface* surface) {
        VkWaylandSurfaceCreateInfoKHR ci{VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR};
        ci.display = display_;
        ci.surface = surface;
        check(vkCreateWaylandSurfaceKHR(instance_, &ci, nullptr, &surface_), "vkCreateWaylandSurfaceKHR");
    }

    void createXcbSurface();
    std::expected<void, std::string> initGpu();
    void closeXcb();

    void pickDevice();

    void createDevice();

    std::uint32_t findMemoryType(std::uint32_t bits, VkMemoryPropertyFlags want) const {
        for (std::uint32_t i = 0; i < memProps_.memoryTypeCount; ++i)
            if ((bits & (1u << i)) && (memProps_.memoryTypes[i].propertyFlags & want) == want) return i;
        throw VkFailure("no suitable Vulkan memory type");
    }

    void createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, VkBuffer& buf,
                      VkDeviceMemory& mem, void** map);

    void createAtlas();

    void createDescriptors();

    void createFrames();

    void createPictureTexture(std::uint32_t size);
    void destroyPictureTexture();
    void uploadPictures();
    void oneShot(const std::function<void(VkCommandBuffer)>& record);

    VkShaderModule makeShader(const std::uint32_t* code, std::size_t bytes);

    void createPipeline();

    // (Re)creates the swapchain for the current requested extent. Leaves extent_ at 0x0
    // (and swapchain_ null) when the surface has no size yet.
    void createSwapchain();
    void recoverFrames();

    // A sampled copy of the frame (taken between the scene and overlay passes) that the glass shader blurs.
    void destroyScene() {
        if (sceneView_) vkDestroyImageView(device_, sceneView_, nullptr);
        if (sceneImage_) vkDestroyImage(device_, sceneImage_, nullptr);
        if (sceneMem_) vkFreeMemory(device_, sceneMem_, nullptr);
        sceneView_ = VK_NULL_HANDLE; sceneImage_ = VK_NULL_HANDLE; sceneMem_ = VK_NULL_HANDLE;
    }

    void createScene();

    void destroySwapchainViews();

    // ------------------------------------------------------------ per frame

    void barrier(VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 srcStage,
                 VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess);

    RenderStatus renderImpl(const DrawList& dl, FontAtlas& font, Color clear);

    // ------------------------------------------------------------ teardown

    void destroy();

    wl_display* display_ = nullptr;
    wl_surface* wlSurface_ = nullptr;
    std::uint32_t xWindow_ = 0;   // non-zero: presenting to this X11 window
    void* xcbLib_ = nullptr;      // dlopen handle of libxcb
    void* xcbConn_ = nullptr;     // xcb_connection_t*
    void (*xcbDisconnect_)(void*) = nullptr;
    bool needInit_ = false;
    int testFrames_ = 0;
    bool stalled_ = false;
    std::chrono::steady_clock::time_point stallSince_{};
    std::chrono::steady_clock::time_point nextRebuild_{};
    VkInstance instance_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice phys_ = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memProps_{};
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    std::uint32_t queueFamily_ = 0;
    std::string deviceName_;

    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat format_ = VK_FORMAT_UNDEFINED;
    VkExtent2D extent_{};
    std::vector<VkImage> images_;
    std::vector<VkImageView> views_;
    std::vector<VkSemaphore> renderDone_;
    std::uint32_t reqW_ = 0, reqH_ = 0;
    bool swapDirty_ = true;

    ImageAtlas* pics_ = nullptr;
    VkImage picImage_ = VK_NULL_HANDLE;
    VkDeviceMemory picMem_ = VK_NULL_HANDLE;
    VkImageView picView_ = VK_NULL_HANDLE;
    std::uint32_t picSize_ = 0;

    VkImage atlasImage_ = VK_NULL_HANDLE;
    VkDeviceMemory atlasMem_ = VK_NULL_HANDLE;
    VkImageView atlasView_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    bool atlasReady_ = false;

    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descPool_ = VK_NULL_HANDLE;
    VkDescriptorSet descSet_ = VK_NULL_HANDLE;
    VkPipelineLayout pipeLayout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkPipeline erasePipeline_ = VK_NULL_HANDLE;
    VkPipeline glassPipeline_ = VK_NULL_HANDLE;
    VkSampler linearSampler_ = VK_NULL_HANDLE;
    VkDescriptorSet glassSet_ = VK_NULL_HANDLE;
    VkImage sceneImage_ = VK_NULL_HANDLE;
    VkDeviceMemory sceneMem_ = VK_NULL_HANDLE;
    VkImageView sceneView_ = VK_NULL_HANDLE;
    RendererConfig cfg_;
    bool soft_ = false;
    SoftRenderer sr_;
    DamageTracker damage_;
    Damage lastDamage_, pending_;   // what the last frame changed; what earlier frames changed that no presenter has shown yet
    bool pendingFull_ = false;
    DamagePresenter presentD_;
    Presenter present_;
    bool presentAlpha_ = true;
    std::vector<std::uint8_t> softPx_;
    RenderStatus renderSoft(const DrawList& dl, FontAtlas& font, Color clear);
    std::expected<void, std::string> initSoft();
    bool translucent_ = false, probed_ = false, noAlpha_ = false;

    std::array<Frame, kFramesInFlight> frames_{};
    int frameIdx_ = 0;

    std::string shotPath_;
    bool shotDone_ = false, canShot_ = false;
};

}  // namespace darksister
