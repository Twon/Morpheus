#include <morpheus/core/conformance/bit_cast.hpp>
#include <morpheus/core/conformance/format.hpp>
#include <morpheus/gfx/gl4/prerequisites.hpp>
#include <morpheus/gfx/gl4/xgl/context.hpp>
#include <morpheus/gfx/gl4/xgl/verify.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

#include <GL/glx.h>
#include <GL/glxext.h>

namespace morpheus::gfx::gl4::xgl
{

static_assert(std::is_same_v<Context::DisplayHandle, ::Display*>);
static_assert(std::is_same_v<Context::WindowHandle, ::Window>);
static_assert(std::is_same_v<Context::DrawableHandle, ::GLXDrawable>);
static_assert(std::is_same_v<Context::PbufferHandle, ::GLXPbuffer>);
static_assert(std::is_same_v<Context::FBConfigHandle, ::GLXFBConfig>);
static_assert(std::is_same_v<Context::GLContextHandle, ::GLXContext>);

#ifdef GLX_CONTEXT_MAJOR_VERSION_ARB
static_assert(detail::kContextMajorVersionArb == GLX_CONTEXT_MAJOR_VERSION_ARB);
#endif
#ifdef GLX_CONTEXT_MINOR_VERSION_ARB
static_assert(detail::kContextMinorVersionArb == GLX_CONTEXT_MINOR_VERSION_ARB);
#endif
#ifdef GLX_CONTEXT_FLAGS_ARB
static_assert(detail::kContextFlagsArb == GLX_CONTEXT_FLAGS_ARB);
#endif
#ifdef GLX_CONTEXT_DEBUG_BIT_ARB
static_assert(detail::kContextDebugBitArb == GLX_CONTEXT_DEBUG_BIT_ARB);
#endif
#ifdef GLX_CONTEXT_FORWARD_COMPATIBLE_BIT_ARB
static_assert(detail::kContextForwardCompatibleBitArb == GLX_CONTEXT_FORWARD_COMPATIBLE_BIT_ARB);
#endif
#ifdef GLX_CONTEXT_PROFILE_MASK_ARB
static_assert(detail::kContextProfileMaskArb == GLX_CONTEXT_PROFILE_MASK_ARB);
#endif
#ifdef GLX_CONTEXT_CORE_PROFILE_BIT_ARB
static_assert(detail::kContextCoreProfileBitArb == GLX_CONTEXT_CORE_PROFILE_BIT_ARB);
#endif
#ifdef GLX_CONTEXT_COMPATIBILITY_PROFILE_BIT_ARB
static_assert(detail::kContextCompatibilityProfileBitArb == GLX_CONTEXT_COMPATIBILITY_PROFILE_BIT_ARB);
#endif
#ifdef GLX_SWAP_INTERVAL_EXT
static_assert(detail::kSwapIntervalExt == static_cast<unsigned int>(GLX_SWAP_INTERVAL_EXT));
#endif

namespace
{

constexpr std::size_t kErrorTextBufferSize = 256u;
constexpr int kMinGlxMajorVersion = 1;
constexpr int kMinGlxMinorVersion = 3;
constexpr int kDefaultColorChannelBits = 8;
constexpr int kDefaultDepthBits = 24;
constexpr int kDefaultStencilBits = 8;
constexpr int kDefaultPbufferExtent = 1;

template <typename T>
using XGLExpected = conf::exp::expected<T, std::string>;

#ifdef GLX_ARB_create_context
using CreateContextAttribsArbFn = PFNGLXCREATECONTEXTATTRIBSARBPROC;
#else
using CreateContextAttribsArbFn = ::GLXContext (*)(::Display*, ::GLXFBConfig, ::GLXContext, Bool, int const*);
#endif
using SwapIntervalExtFn = void (*)(::Display*, ::GLXDrawable, int);
using SwapIntervalMesaFn = int (*)(unsigned int);
using GetSwapIntervalMesaFn = int (*)();
using SwapIntervalSgiFn = int (*)(int);

struct XFreeDeleter
{
    void operator()(void* const ptr) const noexcept
    {
        if (ptr != nullptr)
        {
            XFree(ptr);
        }
    }
};

using FBConfigListPtr = std::unique_ptr<::GLXFBConfig, XFreeDeleter>;
using VisualInfoPtr = std::unique_ptr<::XVisualInfo, XFreeDeleter>;

[[nodiscard]] auto toGlBindingHandle(::GLXContext ctx) noexcept -> glbinding::ContextHandle
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    return static_cast<glbinding::ContextHandle>(reinterpret_cast<std::uintptr_t>(ctx));
}

[[nodiscard]] auto resolveGlProcAddress(char const* const name) -> glbinding::ProcAddress
{
    if (name == nullptr)
    {
        return nullptr;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    auto const proc = glXGetProcAddressARB(reinterpret_cast<GLubyte const*>(name));
    // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
    return proc != nullptr ? conf::bit::bit_cast<glbinding::ProcAddress>(proc) : nullptr;
}

/// Manages per-context glbinding slots so multi-context switching and destruction never corrupt slot 0.
class GlBindingContextRegistry
{
public:
    static auto registerContext(::GLXContext ctx) -> void
    {
        if (ctx == nullptr)
        {
            return;
        }
        auto const handle = toGlBindingHandle(ctx);
        std::scoped_lock const lock(sMutex);
        if (sRegistered.insert(handle).second)
        {
            glbinding::initialize(handle, &resolveGlProcAddress, false, false);
        }
    }

    static auto useContext(::GLXContext ctx) noexcept -> void
    {
        if (ctx == nullptr)
        {
            return;
        }
        auto const handle = toGlBindingHandle(ctx);
        try
        {
            std::scoped_lock const lock(sMutex);
            if (sRegistered.contains(handle))
            {
                glbinding::useContext(handle);
            }
        }
        catch (...) // NOLINT(bugprone-empty-catch) // LCOV_EXCL_LINE
        {
            // Keep noexcept context switching/teardown from terminating if glbinding throws.
        }
    }

    static auto releaseContext(::GLXContext ctx) noexcept -> void
    {
        if (ctx == nullptr)
        {
            return;
        }
        auto const handle = toGlBindingHandle(ctx);
        try
        {
            std::scoped_lock const lock(sMutex);
            if (sRegistered.erase(handle) > 0u)
            {
                glbinding::releaseContext(handle);
            }
        }
        catch (...) // NOLINT(bugprone-empty-catch) // LCOV_EXCL_LINE
        {
            // Keep noexcept context switching/teardown from terminating if glbinding throws.
        }
    }

private:
    inline static std::mutex sMutex{};
    inline static std::unordered_set<glbinding::ContextHandle> sRegistered{};
};

/// Installs a process-wide X11 error handler for the lifetime of the scope so protocol errors
/// generated by requests issued within this scope on \p display are captured cleanly instead of aborting.
/// Unrelated errors (on other displays or from requests queued before this scope) are forwarded to the
/// previously installed handler without touching this scope's captured error state.
class ScopedXErrorHandler
{
public:
    explicit ScopedXErrorHandler(::Display* const display) noexcept
        : mLock(sMutex)
        , mDisplay(display)
        , mPreviousHandler(installHandler(display))
    {}

    ScopedXErrorHandler(ScopedXErrorHandler const&) = delete;
    auto operator=(ScopedXErrorHandler const&) -> ScopedXErrorHandler& = delete;
    ScopedXErrorHandler(ScopedXErrorHandler&&) = delete;
    auto operator=(ScopedXErrorHandler&&) -> ScopedXErrorHandler& = delete;

    ~ScopedXErrorHandler() noexcept
    {
        if (mDisplay != nullptr)
        {
            XSync(mDisplay, False);
        }
        XSetErrorHandler(mPreviousHandler);
        sTargetDisplay.store(nullptr, std::memory_order_release);
        sPreviousHandler.store(nullptr, std::memory_order_release);
    }

    auto syncAndCheck() noexcept -> bool
    {
        if (mDisplay != nullptr)
        {
            XSync(mDisplay, False);
        }
        return (sCapturedError.load(std::memory_order_acquire) & kErrorOccurredBit) != 0u;
    }

    [[nodiscard]] auto describeOrDefault(std::string_view const fallback) const -> std::string
    {
        auto const captured = sCapturedError.load(std::memory_order_acquire);
        if ((captured & kErrorOccurredBit) == 0u)
        {
            return std::string{fallback};
        }

        auto const errorCode = static_cast<unsigned int>((captured >> kErrorCodeShift) & kByteMask);
        auto const requestCode = static_cast<unsigned int>((captured >> kRequestCodeShift) & kByteMask);
        auto const minorCode = static_cast<unsigned int>(captured & kByteMask);

        std::array<char, kErrorTextBufferSize> buffer{};
        if (mDisplay != nullptr)
        {
            XGetErrorText(mDisplay, static_cast<int>(errorCode), buffer.data(), static_cast<int>(buffer.size()));
        }
        return conf::fmt::format(
            "X11 error {} (request {}, minor {}): {}", errorCode, requestCode, minorCode, buffer.front() != '\0' ? buffer.data() : "Unknown X11 error");
    }

private:
    static constexpr std::uint32_t kErrorOccurredBit = 1u << 31u;
    static constexpr std::uint32_t kErrorCodeShift = 16u;
    static constexpr std::uint32_t kRequestCodeShift = 8u;
    static constexpr std::uint32_t kByteMask = 0xFFu;

    static auto installHandler(::Display* const display) noexcept -> XErrorHandler
    {
        sCapturedError.store(0u, std::memory_order_release);
        sStartSerial.store(display != nullptr ? NextRequest(display) : 0ul, std::memory_order_release);
        sTargetDisplay.store(display, std::memory_order_release);
        auto const previous = XSetErrorHandler(&ScopedXErrorHandler::handleError);
        sPreviousHandler.store(previous, std::memory_order_release);
        return previous;
    }

    static auto handleError(::Display* const display, ::XErrorEvent* const event) noexcept -> int
    {
        ::Display const* const targetDisplay = sTargetDisplay.load(std::memory_order_acquire);
        auto const startSerial = sStartSerial.load(std::memory_order_acquire);

        bool const matchesDisplay = targetDisplay != nullptr && display == targetDisplay;
        bool const matchesSerial = event != nullptr && detail::isSerialAtOrAfter(event->serial, startSerial);
        if (matchesDisplay && matchesSerial)
        {
            std::uint32_t const packed = kErrorOccurredBit | (static_cast<std::uint32_t>(event->error_code) << kErrorCodeShift) |
                                         (static_cast<std::uint32_t>(event->request_code) << kRequestCodeShift) | static_cast<std::uint32_t>(event->minor_code);
            std::uint32_t expected = 0u;
            sCapturedError.compare_exchange_strong(expected, packed, std::memory_order_acq_rel);
            return 0;
        }

        if (auto const previous = sPreviousHandler.load(std::memory_order_acquire); previous != nullptr)
        {
            return previous(display, event);
        }
        return 0;
    }

    inline static std::mutex sMutex{};
    inline static std::atomic<::Display*> sTargetDisplay{nullptr};
    inline static std::atomic<unsigned long> sStartSerial{0ul};
    inline static std::atomic<XErrorHandler> sPreviousHandler{nullptr};
    inline static std::atomic<std::uint32_t> sCapturedError{0u};

    std::unique_lock<std::mutex> mLock;
    ::Display* mDisplay = nullptr;
    XErrorHandler mPreviousHandler = nullptr;
};

/// Temporarily activates a Context (and its drawable) for GLX extensions that act on the calling thread's
/// current context/drawable, restoring the previous context on scope exit without throwing.
class ScopedCurrentContext
{
public:
    ScopedCurrentContext() = default;

    ScopedCurrentContext(ScopedCurrentContext const&) = delete;
    auto operator=(ScopedCurrentContext const&) -> ScopedCurrentContext& = delete;
    ScopedCurrentContext(ScopedCurrentContext&&) = delete;
    auto operator=(ScopedCurrentContext&&) -> ScopedCurrentContext& = delete;

    [[nodiscard]] auto activate(Context& context) -> XGLExpected<void>
    {
        if (glXGetCurrentContext() == context.getGL() && glXGetCurrentDrawable() == context.getDrawable())
        {
            return {};
        }

        mPreviousDisplay = glXGetCurrentDisplay();
        mPreviousDrawDrawable = glXGetCurrentDrawable();
        mPreviousReadDrawable = glXGetCurrentReadDrawable();
        mPreviousContext = glXGetCurrentContext();

        auto previous = context.enable();
        if (!previous)
        {
            return conf::exp::unexpected(std::move(previous).error());
        }

        mActiveDisplay = context.getDisplay();
        mShouldRestore = true;
        return {};
    }

    ~ScopedCurrentContext() noexcept
    {
        if (!mShouldRestore)
        {
            return;
        }

        if (mPreviousContext != nullptr && mPreviousDisplay != nullptr)
        {
            if (glXMakeContextCurrent(mPreviousDisplay, mPreviousDrawDrawable, mPreviousReadDrawable, mPreviousContext) == True)
            {
                GlBindingContextRegistry::useContext(mPreviousContext);
            }
        }
        else if (::Display* const targetDisplay = glXGetCurrentDisplay() != nullptr ? glXGetCurrentDisplay() : mActiveDisplay; targetDisplay != nullptr)
        {
            glXMakeContextCurrent(targetDisplay, None, None, nullptr);
        }
    }

private:
    ::Display* mActiveDisplay = nullptr;
    ::Display* mPreviousDisplay = nullptr;
    ::GLXDrawable mPreviousDrawDrawable = None;
    ::GLXDrawable mPreviousReadDrawable = None;
    ::GLXContext mPreviousContext = nullptr;
    bool mShouldRestore = false;
};

template <typename Fn>
[[nodiscard]] auto resolveGlxExtension(char const* const name) noexcept -> Fn
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    auto const proc = glXGetProcAddressARB(reinterpret_cast<GLubyte const*>(name));
    // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
    return proc != nullptr ? conf::bit::bit_cast<Fn>(proc) : nullptr;
}

[[nodiscard]] auto defaultWindowFBConfigAttributes() noexcept
{
    return std::to_array<Context::PixelFormatAttribute>({
        GLX_X_RENDERABLE,
        True,
        GLX_DRAWABLE_TYPE,
        GLX_WINDOW_BIT,
        GLX_RENDER_TYPE,
        GLX_RGBA_BIT,
        GLX_X_VISUAL_TYPE,
        GLX_TRUE_COLOR,
        GLX_RED_SIZE,
        kDefaultColorChannelBits,
        GLX_GREEN_SIZE,
        kDefaultColorChannelBits,
        GLX_BLUE_SIZE,
        kDefaultColorChannelBits,
        GLX_DEPTH_SIZE,
        kDefaultDepthBits,
        GLX_STENCIL_SIZE,
        kDefaultStencilBits,
        GLX_DOUBLEBUFFER,
        True,
        None,
    });
}

[[nodiscard]] auto defaultPbufferFBConfigAttributes() noexcept
{
    return std::to_array<Context::PixelFormatAttribute>({
        GLX_DRAWABLE_TYPE,
        GLX_PBUFFER_BIT,
        GLX_RENDER_TYPE,
        GLX_RGBA_BIT,
        GLX_RED_SIZE,
        kDefaultColorChannelBits,
        GLX_GREEN_SIZE,
        kDefaultColorChannelBits,
        GLX_BLUE_SIZE,
        kDefaultColorChannelBits,
        GLX_DEPTH_SIZE,
        kDefaultDepthBits,
        GLX_STENCIL_SIZE,
        kDefaultStencilBits,
        None,
    });
}

[[nodiscard]] auto queryGlxExtensions(::Display* const display, int const screen) noexcept -> std::string_view
{
    char const* const extensions = glXQueryExtensionsString(display, screen);
    return extensions != nullptr ? std::string_view{extensions} : std::string_view{};
}

[[nodiscard]] auto verifyGlxVersion(::Display* const display) -> XGLExpected<void>
{
    int major = 0;
    int minor = 0;
    if (glXQueryVersion(display, &major, &minor) == False)
    {
        return conf::exp::unexpected(std::string{"Failed to query GLX version: GLX extension is unavailable on this X11 display"}); // LCOV_EXCL_LINE
    }
    if (major < kMinGlxMajorVersion || (major == kMinGlxMajorVersion && minor < kMinGlxMinorVersion))
    {
        return conf::exp::unexpected(conf::fmt::format("GLX 1.3 or higher is required (found {}.{})", major, minor)); // LCOV_EXCL_LINE
    }
    return {};
}

struct WindowTarget
{
    int screen = 0;
    ::VisualID visualId = 0u;
};

[[nodiscard]] auto chooseWindowFBConfig(::Display* const display, WindowTarget const target, std::span<Context::PixelFormatAttribute const> const attributes)
    -> XGLExpected<::GLXFBConfig>
{
    auto normalised = detail::normaliseFBConfigAttributes(attributes);
    if (!normalised)
    {
        return conf::exp::unexpected(std::move(normalised).error());
    }

    int numConfigs = 0;
    FBConfigListPtr const configs(glXChooseFBConfig(display, target.screen, normalised.value().data(), &numConfigs));
    if (!configs || numConfigs <= 0)
    {
        return conf::exp::unexpected(std::string{"Failed to choose GLX framebuffer configuration: no matching FBConfig found"});
    }

    for (int index = 0; index < numConfigs; ++index)
    {
        ::GLXFBConfig candidate = configs.get()[static_cast<std::size_t>(index)];
        int drawableType = 0;
        if (glXGetFBConfigAttrib(display, candidate, GLX_DRAWABLE_TYPE, &drawableType) != Success ||
            (static_cast<unsigned int>(drawableType) & static_cast<unsigned int>(GLX_WINDOW_BIT)) == 0u)
        {
            continue;
        }

        VisualInfoPtr const visualInfo(glXGetVisualFromFBConfig(display, candidate));
        if (visualInfo && visualInfo->visualid == target.visualId)
        {
            return candidate;
        }
    }

    return conf::exp::unexpected(conf::fmt::format("Failed to choose GLX framebuffer configuration: no matching FBConfig found for X11 window visual 0x{:x}",
                                                   static_cast<unsigned long>(target.visualId)));
}

[[nodiscard]] auto choosePbufferFBConfig(::Display* const display, int const screen, std::span<Context::PixelFormatAttribute const> const attributes)
    -> XGLExpected<::GLXFBConfig>
{
    auto normalised = detail::normaliseFBConfigAttributes(attributes);
    if (!normalised)
    {
        return conf::exp::unexpected(std::move(normalised).error());
    }

    int numConfigs = 0;
    FBConfigListPtr const configs(glXChooseFBConfig(display, screen, normalised.value().data(), &numConfigs));
    if (!configs || numConfigs <= 0)
    {
        return conf::exp::unexpected(std::string{"Failed to choose GLX framebuffer configuration: no matching FBConfig found"});
    }

    for (int index = 0; index < numConfigs; ++index)
    {
        ::GLXFBConfig candidate = configs.get()[static_cast<std::size_t>(index)];
        int drawableType = 0;
        if (glXGetFBConfigAttrib(display, candidate, GLX_DRAWABLE_TYPE, &drawableType) == Success &&
            (static_cast<unsigned int>(drawableType) & static_cast<unsigned int>(GLX_PBUFFER_BIT)) != 0u)
        {
            return candidate;
        }
    }

    return conf::exp::unexpected(std::string{"Failed to choose GLX framebuffer configuration: no pbuffer-capable FBConfig found"});
}

[[nodiscard]] auto createPbuffer(::Display* const display, ::GLXFBConfig fbConfig) -> XGLExpected<detail::PbufferResource>
{
    static constexpr auto kPbufferAttribs = std::to_array<int>({
        GLX_PBUFFER_WIDTH,
        kDefaultPbufferExtent,
        GLX_PBUFFER_HEIGHT,
        kDefaultPbufferExtent,
        None,
    });

    ScopedXErrorHandler errorHandler(display);
    ::GLXPbuffer const pbuffer = glXCreatePbuffer(display, fbConfig, kPbufferAttribs.data());
    if (pbuffer == 0u || errorHandler.syncAndCheck())
    {
        if (pbuffer != 0u)
        {
            glXDestroyPbuffer(display, pbuffer); // LCOV_EXCL_LINE
        }
        return conf::exp::unexpected(conf::fmt::format("Failed to create GLX pbuffer: {}", errorHandler.describeOrDefault("glXCreatePbuffer returned 0")));
    }

    return detail::PbufferResource(pbuffer,
                                   [display](Context::PbufferHandle const handle) noexcept
                                   {
                                       if (display != nullptr && handle != Context::PbufferHandle{0})
                                       {
                                           glXDestroyPbuffer(display, handle);
                                       }
                                   });
}

[[nodiscard]] auto
createGLXContext(::Display* const display, int const screen, ::GLXFBConfig fbConfig, Context::Attributes const& contextAttributes, ::GLXContext shareContext)
    -> XGLExpected<detail::GLContextResource>
{
    auto const extensions = queryGlxExtensions(display, screen);
    bool const supportsCreateContextArb = detail::hasExtension(extensions, "GLX_ARB_create_context");
    bool const supportsProfileMask = detail::hasExtension(extensions, "GLX_ARB_create_context_profile");

    auto attribsResult = detail::buildContextAttributes(contextAttributes, supportsProfileMask);
    if (!attribsResult)
    {
        return conf::exp::unexpected(std::move(attribsResult).error());
    }

    if (!supportsCreateContextArb && !detail::canUseLegacyContextCreation(contextAttributes))
    {
        return conf::exp::unexpected(conf::fmt::format("Failed to create OpenGL {}.{} context: GLX_ARB_create_context extension is not supported",
                                                       contextAttributes.majorVersion,
                                                       contextAttributes.minorVersion));
    }

    ::GLXContext glxContext = nullptr;
    {
        ScopedXErrorHandler errorHandler(display);
        if (supportsCreateContextArb)
        {
            auto const createContextAttribsArb = resolveGlxExtension<CreateContextAttribsArbFn>("glXCreateContextAttribsARB");
            if (createContextAttribsArb == nullptr)
            {
                return conf::exp::unexpected(
                    std::string{"Failed to create OpenGL context: glXCreateContextAttribsARB entry point not found"}); // LCOV_EXCL_LINE
            }

            glxContext = createContextAttribsArb(display, fbConfig, shareContext, True, attribsResult.value().data());
        }
        else
        {
            // LCOV_EXCL_START
            glxContext = glXCreateNewContext(display, fbConfig, GLX_RGBA_TYPE, shareContext, True);
            // LCOV_EXCL_STOP
        }

        if (glxContext == nullptr || errorHandler.syncAndCheck())
        {
            if (glxContext != nullptr)
            {
                glXDestroyContext(display, glxContext); // LCOV_EXCL_LINE
            }
            return conf::exp::unexpected(
                conf::fmt::format("Failed to create OpenGL context: {}", errorHandler.describeOrDefault("GLX context creation returned null")));
        }
    }

    GlBindingContextRegistry::registerContext(glxContext);

    return detail::GLContextResource(glxContext,
                                     [display](Context::GLContextHandle ctx) noexcept
                                     {
                                         if (ctx == nullptr || display == nullptr)
                                         {
                                             return;
                                         }
                                         GlBindingContextRegistry::releaseContext(ctx);
                                         if (glXGetCurrentContext() == ctx)
                                         {
                                             ::Display* const currentDisplay = glXGetCurrentDisplay();
                                             glXMakeContextCurrent(currentDisplay != nullptr ? currentDisplay : display, None, None, nullptr);
                                         }
                                         glXDestroyContext(display, ctx);
                                     });
}

[[nodiscard]] auto setSwapIntervalExt(::Display* const display, ::GLXDrawable const drawable, std::string_view const extensions, std::int32_t const interval)
    -> std::optional<XGLExpected<void>>
{
    if (!detail::hasExtension(extensions, "GLX_EXT_swap_control"))
    {
        return std::nullopt;
    }

    if (interval < 0 && !detail::hasExtension(extensions, "GLX_EXT_swap_control_tear"))
    {
        return XGLExpected<void>{conf::exp::unexpected(std::string{"Failed to set swap interval: negative swap interval requires GLX_EXT_swap_control_tear"})};
    }

    auto const swapIntervalExt = resolveGlxExtension<SwapIntervalExtFn>("glXSwapIntervalEXT");
    if (swapIntervalExt == nullptr)
    {
        return std::nullopt;
    }

    ScopedXErrorHandler errorHandler(display);
    swapIntervalExt(display, drawable, interval);
    if (errorHandler.syncAndCheck())
    {
        return XGLExpected<void>{
            conf::exp::unexpected(conf::fmt::format("Failed to set swap interval: {}", errorHandler.describeOrDefault("glXSwapIntervalEXT failed")))};
    }
    return XGLExpected<void>{};
}

[[nodiscard]] auto setSwapIntervalMesa(Context& context, std::string_view const extensions, std::int32_t const interval) -> std::optional<XGLExpected<void>>
{
    if (!detail::hasExtension(extensions, "GLX_MESA_swap_control"))
    {
        return std::nullopt;
    }

    if (interval < 0)
    {
        return XGLExpected<void>{
            conf::exp::unexpected(std::string{"Failed to set swap interval: GLX_MESA_swap_control does not support negative swap intervals"})};
    }

    auto const swapIntervalMesa = resolveGlxExtension<SwapIntervalMesaFn>("glXSwapIntervalMESA");
    if (swapIntervalMesa == nullptr)
    {
        return std::nullopt;
    }

    ScopedCurrentContext guard;
    if (auto activated = guard.activate(context); !activated)
    {
        return XGLExpected<void>{conf::exp::unexpected(std::move(activated).error())};
    }

    if (int const status = swapIntervalMesa(static_cast<unsigned int>(interval)); status != 0)
    {
        return XGLExpected<void>{conf::exp::unexpected(conf::fmt::format("Failed to set swap interval: {}", getErrorMessage(status)))};
    }
    return XGLExpected<void>{};
}

[[nodiscard]] auto setSwapIntervalSgi(Context& context, std::string_view const extensions, std::int32_t const interval) -> std::optional<XGLExpected<void>>
{
    if (!detail::hasExtension(extensions, "GLX_SGI_swap_control"))
    {
        return std::nullopt;
    }

    if (interval <= 0)
    {
        return XGLExpected<void>{conf::exp::unexpected(std::string{"Failed to set swap interval: GLX_SGI_swap_control requires a positive swap interval"})};
    }

    auto const swapIntervalSgi = resolveGlxExtension<SwapIntervalSgiFn>("glXSwapIntervalSGI");
    if (swapIntervalSgi == nullptr)
    {
        return std::nullopt;
    }

    ScopedCurrentContext guard;
    if (auto activated = guard.activate(context); !activated)
    {
        return XGLExpected<void>{conf::exp::unexpected(std::move(activated).error())};
    }

    if (int const status = swapIntervalSgi(interval); status != 0)
    {
        return XGLExpected<void>{conf::exp::unexpected(conf::fmt::format("Failed to set swap interval: {}", getErrorMessage(status)))};
    }
    return XGLExpected<void>{};
}

} // namespace

auto Context::createHeadless(DisplayHandle display,
                             detail::DisplayResource&& ownedDisplay,
                             std::span<PixelFormatAttribute const> const fbAttributes,
                             Attributes const& contextAttributes,
                             GLContextHandle shareContext) -> Expected
{
    if (auto versionResult = verifyGlxVersion(display); !versionResult)
    {
        return conf::exp::unexpected(std::move(versionResult).error());
    }

    int const screen = DefaultScreen(display);
    auto fbConfigResult = choosePbufferFBConfig(display, screen, fbAttributes);
    if (!fbConfigResult)
    {
        return conf::exp::unexpected(std::move(fbConfigResult).error());
    }

    auto pbufferResult = createPbuffer(display, fbConfigResult.value());
    if (!pbufferResult)
    {
        return conf::exp::unexpected(std::move(pbufferResult).error());
    }

    auto glContextResult = createGLXContext(display, screen, fbConfigResult.value(), contextAttributes, shareContext);
    if (!glContextResult)
    {
        return conf::exp::unexpected(std::move(glContextResult).error());
    }

    auto const pbufferHandle = pbufferResult.value().get();
    return Context(std::nullopt,
                   display,
                   pbufferHandle,
                   fbConfigResult.value(),
                   screen,
                   std::move(ownedDisplay),
                   std::move(pbufferResult).value(),
                   std::move(glContextResult).value());
}

auto getErrorMessage(int const errorCode) -> std::string
{
    switch (errorCode)
    {
    case GLX_BAD_SCREEN:
        return "GLX_BAD_SCREEN";
    case GLX_BAD_ATTRIBUTE:
        return "GLX_BAD_ATTRIBUTE";
    case GLX_NO_EXTENSION:
        return "GLX_NO_EXTENSION";
    case GLX_BAD_VISUAL:
        return "GLX_BAD_VISUAL";
    case GLX_BAD_CONTEXT:
        return "GLX_BAD_CONTEXT";
    case GLX_BAD_VALUE:
        return "GLX_BAD_VALUE";
    case GLX_BAD_ENUM:
        return "GLX_BAD_ENUM";
    default:
        return conf::fmt::format("Unknown GLX error ({})", errorCode);
    }
}

auto Context::create(DisplayHandle display,
                     WindowHandle const window,
                     std::span<PixelFormatAttribute const> const fbAttributes,
                     Attributes const& contextAttributes,
                     GLContextHandle shareContext) -> Expected
{
    if (display == nullptr)
    {
        return conf::exp::unexpected(std::string{"Failed to create OpenGL context: X11 display is null"});
    }
    if (window == WindowHandle{0})
    {
        return conf::exp::unexpected(std::string{"Failed to create OpenGL context: X11 window handle is invalid"});
    }

    XWindowAttributes windowAttrs{};
    {
        ScopedXErrorHandler errorHandler(display);
        if (XGetWindowAttributes(display, window, &windowAttrs) == 0 || errorHandler.syncAndCheck())
        {
            return conf::exp::unexpected(
                conf::fmt::format("Failed to query X11 window attributes: {}", errorHandler.describeOrDefault("XGetWindowAttributes failed")));
        }
    }

    if (windowAttrs.screen == nullptr || windowAttrs.visual == nullptr)
    {
        return conf::exp::unexpected(std::string{"Failed to create OpenGL context: X11 window has no associated screen or visual"}); // LCOV_EXCL_LINE
    }

    if (auto versionResult = verifyGlxVersion(display); !versionResult)
    {
        return conf::exp::unexpected(std::move(versionResult).error());
    }

    WindowTarget const target{
        .screen = XScreenNumberOfScreen(windowAttrs.screen),
        .visualId = XVisualIDFromVisual(windowAttrs.visual),
    };

    auto fbConfigResult = chooseWindowFBConfig(display, target, fbAttributes);
    if (!fbConfigResult)
    {
        return conf::exp::unexpected(std::move(fbConfigResult).error());
    }

    auto glContextResult = createGLXContext(display, target.screen, fbConfigResult.value(), contextAttributes, shareContext);
    if (!glContextResult)
    {
        return conf::exp::unexpected(std::move(glContextResult).error());
    }

    return Context(window,
                   display,
                   window,
                   fbConfigResult.value(),
                   target.screen,
                   detail::DisplayResource{},
                   detail::PbufferResource{},
                   std::move(glContextResult).value());
}

auto Context::create(DisplayHandle display, WindowHandle const window, Attributes const& contextAttributes, GLContextHandle shareContext) -> Expected
{
    auto const attributes = defaultWindowFBConfigAttributes();
    return create(display, window, attributes, contextAttributes, shareContext);
}

auto Context::create(DisplayHandle display,
                     std::span<PixelFormatAttribute const> const fbAttributes,
                     Attributes const& contextAttributes,
                     GLContextHandle shareContext) -> Expected
{
    if (display == nullptr)
    {
        return conf::exp::unexpected(std::string{"Failed to create headless OpenGL context: X11 display is null"});
    }

    return createHeadless(display, detail::DisplayResource{}, fbAttributes, contextAttributes, shareContext);
}

auto Context::create(DisplayHandle display, Attributes const& contextAttributes, GLContextHandle shareContext) -> Expected
{
    auto const attributes = defaultPbufferFBConfigAttributes();
    return create(display, attributes, contextAttributes, shareContext);
}

auto Context::create(std::span<PixelFormatAttribute const> const fbAttributes, Attributes const& contextAttributes) -> Expected
{
    auto displayResult = gfx::x11::makeDisplay();
    if (!displayResult)
    {
        return conf::exp::unexpected("Failed to open X11 display for OpenGL context: " + std::move(displayResult).error());
    }

    DisplayHandle rawDisplay = displayResult.value().release();
    detail::DisplayResource ownedDisplay(rawDisplay,
                                         [](DisplayHandle dpy) noexcept
                                         {
                                             if (dpy != nullptr)
                                             {
                                                 XCloseDisplay(dpy);
                                             }
                                         });

    return createHeadless(rawDisplay, std::move(ownedDisplay), fbAttributes, contextAttributes, nullptr);
}

auto Context::create(Attributes const& contextAttributes) -> Expected
{
    auto const attributes = defaultPbufferFBConfigAttributes();
    return create(attributes, contextAttributes);
}

Context::Context(std::optional<WindowHandle> const window,
                 DisplayHandle display,
                 DrawableHandle const drawable,
                 FBConfigHandle fbConfig,
                 int const screen,
                 detail::DisplayResource&& ownedDisplay,
                 detail::PbufferResource&& ownedPbuffer,
                 detail::GLContextResource&& glContext) noexcept
    : mOwningWindow(window)
    , mDisplay(display)
    , mDrawable(drawable)
    , mReadDrawable(drawable)
    , mFBConfig(fbConfig)
    , mScreen(screen)
    , mOwnedDisplay(std::move(ownedDisplay))
    , mOwnedPbuffer(std::move(ownedPbuffer))
    , mGLContext(std::move(glContext))
{}

Context::Context()
    : mDisplay(glXGetCurrentDisplay())
    , mDrawable(glXGetCurrentDrawable())
    , mReadDrawable(glXGetCurrentReadDrawable())
    , mGLContext(glXGetCurrentContext(), [](GLContextHandle) noexcept {})
{
    if (mDisplay != nullptr)
    {
        mScreen = DefaultScreen(mDisplay);
        if (mGLContext)
        {
            int queriedScreen = 0;
            if (glXQueryContext(mDisplay, mGLContext.get(), GLX_SCREEN, &queriedScreen) == Success)
            {
                mScreen = queriedScreen;
            }
        }
    }
}

Context::Context(Context&& rhs) noexcept
    : mOwningWindow(std::exchange(rhs.mOwningWindow, std::nullopt))
    , mDisplay(std::exchange(rhs.mDisplay, nullptr))
    , mDrawable(std::exchange(rhs.mDrawable, DrawableHandle{0}))
    , mReadDrawable(std::exchange(rhs.mReadDrawable, DrawableHandle{0}))
    , mFBConfig(std::exchange(rhs.mFBConfig, nullptr))
    , mScreen(std::exchange(rhs.mScreen, 0))
    , mOwnedDisplay(std::move(rhs.mOwnedDisplay))
    , mOwnedPbuffer(std::move(rhs.mOwnedPbuffer))
    , mGLContext(std::move(rhs.mGLContext))
{}

auto Context::operator=(Context&& rhs) noexcept -> Context&
{
    if (this != &rhs)
    {
        // Release resources in strict reverse dependency order:
        // 1. Destroy the old OpenGL context while its drawable and display are still valid.
        // 2. Destroy any old owned offscreen pbuffer while its display is still open.
        // 3. Preserve our owned X11 display when rhs borrows the exact same connection;
        //    otherwise close our old owned display before taking ownership of rhs's display.
        mGLContext.reset();
        mOwnedPbuffer.reset();

        bool const rhsBorrowsOurDisplay = mOwnedDisplay && !rhs.mOwnedDisplay && rhs.mDisplay == mOwnedDisplay.get();
        if (!rhsBorrowsOurDisplay)
        {
            mOwnedDisplay.reset();
            mOwnedDisplay = std::move(rhs.mOwnedDisplay);
        }

        mOwningWindow = std::exchange(rhs.mOwningWindow, std::nullopt);
        mDisplay = std::exchange(rhs.mDisplay, nullptr);
        mDrawable = std::exchange(rhs.mDrawable, DrawableHandle{0});
        mReadDrawable = std::exchange(rhs.mReadDrawable, DrawableHandle{0});
        mFBConfig = std::exchange(rhs.mFBConfig, nullptr);
        mScreen = std::exchange(rhs.mScreen, 0);
        mOwnedPbuffer = std::move(rhs.mOwnedPbuffer);
        mGLContext = std::move(rhs.mGLContext);
    }
    return *this;
}

auto Context::enable() -> Expected
{
    Context previousContext{};
    if (mGLContext.get() == nullptr)
    {
        ::Display* const targetDisplay = previousContext.getDisplay() != nullptr ? previousContext.getDisplay() : mDisplay;
        if (targetDisplay == nullptr)
        {
            return previousContext;
        }

        ScopedXErrorHandler errorHandler(targetDisplay);
        if (glXMakeContextCurrent(targetDisplay, None, None, nullptr) == False || errorHandler.syncAndCheck())
        {
            return conf::exp::unexpected(
                conf::fmt::format("Failed to clear current OpenGL context: {}", errorHandler.describeOrDefault("glXMakeContextCurrent failed")));
        }
        return previousContext;
    }

    if (mDisplay == nullptr)
    {
        return conf::exp::unexpected(std::string{"Failed to make OpenGL context current: X11 display is null"});
    }

    ScopedXErrorHandler errorHandler(mDisplay);
    if (glXMakeContextCurrent(mDisplay, mDrawable, mReadDrawable, mGLContext.get()) == False || errorHandler.syncAndCheck())
    {
        return conf::exp::unexpected(
            conf::fmt::format("Failed to make OpenGL context current: {}", errorHandler.describeOrDefault("glXMakeContextCurrent failed")));
    }

    GlBindingContextRegistry::useContext(mGLContext.get());
    return previousContext;
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
auto Context::disable() -> void
{
    if (::Display* const currentDisplay = glXGetCurrentDisplay(); currentDisplay != nullptr)
    {
        MORPHEUS_XGL_VERIFY(glXMakeContextCurrent(currentDisplay, None, None, nullptr) == True);
    }
}

auto Context::swapBuffers() -> void
{
    if (mDisplay != nullptr && mDrawable != DrawableHandle{0})
    {
        glXSwapBuffers(mDisplay, mDrawable);
    }
}

auto Context::setSwapInterval(std::int32_t const interval) -> conf::exp::expected<void, std::string>
{
    if (!mGLContext || mDisplay == nullptr || mDrawable == DrawableHandle{0})
    {
        return conf::exp::unexpected(std::string{"Failed to set swap interval: OpenGL context is not initialised"});
    }

    auto const extensions = queryGlxExtensions(mDisplay, mScreen);

    if (auto result = setSwapIntervalExt(mDisplay, mDrawable, extensions, interval); result.has_value())
    {
        return std::move(result).value();
    }

    if (auto result = setSwapIntervalMesa(*this, extensions, interval); result.has_value())
    {
        return std::move(result).value();
    }

    if (auto result = setSwapIntervalSgi(*this, extensions, interval); result.has_value())
    {
        return std::move(result).value();
    }

    return conf::exp::unexpected(std::string{"Failed to set swap interval: no supported GLX swap control extension is available"});
}

auto Context::swapInterval() const -> conf::exp::expected<std::int32_t, std::string>
{
    if (!mGLContext || mDisplay == nullptr || mDrawable == DrawableHandle{0})
    {
        return conf::exp::unexpected(std::string{"Failed to query swap interval: OpenGL context is not initialised"});
    }

    auto const extensions = queryGlxExtensions(mDisplay, mScreen);

    if (detail::hasExtension(extensions, "GLX_EXT_swap_control"))
    {
        ScopedXErrorHandler errorHandler(mDisplay);
        unsigned int value = 0u;
        glXQueryDrawable(mDisplay, mDrawable, detail::kSwapIntervalExt, &value);
        if (errorHandler.syncAndCheck())
        {
            return conf::exp::unexpected(conf::fmt::format("Failed to query swap interval: {}", errorHandler.describeOrDefault("glXQueryDrawable failed")));
        }
        return static_cast<std::int32_t>(value);
    }

    if (detail::hasExtension(extensions, "GLX_MESA_swap_control"))
    {
        if (auto const getSwapIntervalMesa = resolveGlxExtension<GetSwapIntervalMesaFn>("glXGetSwapIntervalMESA"); getSwapIntervalMesa != nullptr)
        {
            if (glXGetCurrentContext() != mGLContext.get() || glXGetCurrentDrawable() != mDrawable)
            {
                return conf::exp::unexpected(
                    std::string{"Failed to query swap interval: context and drawable must be current when using GLX_MESA_swap_control"});
            }
            return static_cast<std::int32_t>(getSwapIntervalMesa());
        }
    }

    return conf::exp::unexpected(std::string{"Failed to query swap interval: no supported GLX swap interval query extension is available"});
}

} // namespace morpheus::gfx::gl4::xgl
