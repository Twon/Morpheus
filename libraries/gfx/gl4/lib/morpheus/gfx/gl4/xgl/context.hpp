#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/gl4/prerequisites.hpp>
#include <morpheus/gfx/gl4/xgl/detail/context.hpp>
#include <morpheus/gfx/platform/x11/primitives.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <utility>

struct __GLXcontextRec;
struct __GLXFBConfigRec;

namespace morpheus::gfx::gl4::xgl
{

namespace detail
{

/// \class HandleResource
///     RAII wrapper for pointer or integer native handles (such as Display*, GLXContext, or GLXPbuffer)
///     that invokes a custom clean-up callable on reset or destruction.
template <typename T>
class HandleResource
{
public:
    using handle_type = T;

    HandleResource() noexcept = default;

    HandleResource(T const handle, std::function<void(T)> releaser) noexcept
        : mHandle(handle)
        , mReleaser(std::move(releaser))
    {}

    HandleResource(HandleResource const&) = delete;
    auto operator=(HandleResource const&) -> HandleResource& = delete;

    HandleResource(HandleResource&& rhs) noexcept
        : mHandle(std::exchange(rhs.mHandle, T{}))
        , mReleaser(std::move(rhs.mReleaser))
    {}

    auto operator=(HandleResource&& rhs) noexcept -> HandleResource&
    {
        if (this != &rhs)
        {
            reset();
            mHandle = std::exchange(rhs.mHandle, T{});
            std::function<void(T)> movedReleaser(std::move(rhs.mReleaser));
            mReleaser.swap(movedReleaser);
        }
        return *this;
    }

    ~HandleResource() noexcept { reset(); }

    [[nodiscard]] auto get() const noexcept -> T { return mHandle; }

    explicit operator bool() const noexcept { return mHandle != T{}; }

    auto reset() noexcept -> void
    {
        if (mHandle != T{})
        {
            auto const handle = std::exchange(mHandle, T{});
            if (mReleaser)
            {
                mReleaser(handle);
            }
        }
    }

private:
    T mHandle{};
    std::function<void(T)> mReleaser;
};

/// \typedef DisplayResource
///     Managed X11 display connection handle.
using DisplayResource = HandleResource<gfx::x11::Display*>;

/// \typedef PbufferResource
///     Managed GLX offscreen pbuffer handle.
using PbufferResource = HandleResource<unsigned long>;

/// \typedef GLContextResource
///     Managed GLX OpenGL context handle.
using GLContextResource = HandleResource<::__GLXcontextRec*>;

} // namespace detail

/// \class Context
///     The Context type stores all of the required Linux X11/GLX resources for an OpenGL 4.x context via RAII handles.
class Context
{
public:
    /// Expected result type for Context creation and activation functions.
    using Expected = conf::exp::expected<Context, std::string>;

    /// Underlying X11 display connection handle (::Display*).
    using DisplayHandle = gfx::x11::Display*;

    /// Underlying X11 window handle (::Window).
    using WindowHandle = gfx::x11::Window;

    /// Underlying GLX drawable handle (::GLXDrawable).
    using DrawableHandle = unsigned long;

    /// Underlying GLX offscreen pbuffer handle (::GLXPbuffer).
    using PbufferHandle = unsigned long;

    /// Underlying GLX framebuffer configuration handle (::GLXFBConfig).
    using FBConfigHandle = ::__GLXFBConfigRec*;

    /// Underlying GLX OpenGL context handle (::GLXContext).
    using GLContextHandle = ::__GLXcontextRec*;

    /// Element type for GLX framebuffer configuration attribute lists.
    using PixelFormatAttribute = int;

    /// OpenGL context profile selection.
    using Profile = xgl::Profile;

    /// OpenGL context creation attributes passed to glXCreateContextAttribsARB.
    using Attributes = ContextAttributes;

    /// Creates a new OpenGL context attached to an X11 window using explicit GLX FBConfig attributes.
    /// \param display The X11 display connection owning \p window (caller retains ownership).
    /// \param window The X11 window to attach the OpenGL context to (caller retains ownership).
    /// \param fbAttributes GLX framebuffer configuration key-value pairs (None termination is ensured automatically if omitted).
    /// \param contextAttributes OpenGL version, profile, and creation flags.
    /// \param shareContext Optional existing GLX context created on \p display to share OpenGL resources with.
    /// \return Returns an expected containing the new OpenGL context or an error message.
    [[nodiscard]] static auto create(DisplayHandle display,
                                     WindowHandle window,
                                     std::span<PixelFormatAttribute const> fbAttributes,
                                     Attributes const& contextAttributes = {},
                                     GLContextHandle shareContext = nullptr) -> Expected;

    /// Creates a new OpenGL context attached to an X11 window using default OpenGL 4 RGBA framebuffer attributes.
    /// \param display The X11 display connection owning \p window (caller retains ownership).
    /// \param window The X11 window to attach the OpenGL context to (caller retains ownership).
    /// \param contextAttributes OpenGL version, profile, and creation flags.
    /// \param shareContext Optional existing GLX context created on \p display to share OpenGL resources with.
    /// \return Returns an expected containing the new OpenGL context or an error message.
    [[nodiscard]] static auto
    create(DisplayHandle display, WindowHandle window, Attributes const& contextAttributes = {}, GLContextHandle shareContext = nullptr) -> Expected;

    /// Creates a new headless (pbuffer-backed) OpenGL context on an existing X11 display connection.
    /// \param display The X11 display connection to create the offscreen drawable and context on (caller retains ownership).
    /// \param fbAttributes GLX framebuffer configuration key-value pairs (None termination is ensured automatically if omitted).
    /// \param contextAttributes OpenGL version, profile, and creation flags.
    /// \param shareContext Optional existing GLX context created on \p display to share OpenGL resources with.
    /// \return Returns an expected containing the new OpenGL context or an error message.
    [[nodiscard]] static auto create(DisplayHandle display,
                                     std::span<PixelFormatAttribute const> fbAttributes,
                                     Attributes const& contextAttributes = {},
                                     GLContextHandle shareContext = nullptr) -> Expected;

    /// Creates a new headless (pbuffer-backed) OpenGL context on an existing X11 display connection using default framebuffer attributes.
    /// \param display The X11 display connection to create the offscreen drawable and context on (caller retains ownership).
    /// \param contextAttributes OpenGL version, profile, and creation flags.
    /// \param shareContext Optional existing GLX context created on \p display to share OpenGL resources with.
    /// \return Returns an expected containing the new OpenGL context or an error message.
    [[nodiscard]] static auto create(DisplayHandle display, Attributes const& contextAttributes = {}, GLContextHandle shareContext = nullptr) -> Expected;

    /// Creates a new headless (pbuffer-backed) OpenGL context owning its own X11 display connection.
    /// \param fbAttributes GLX framebuffer configuration key-value pairs (None termination is ensured automatically if omitted).
    /// \param contextAttributes OpenGL version, profile, and creation flags.
    /// \return Returns an expected containing the new OpenGL context or an error message.
    [[nodiscard]] static auto create(std::span<PixelFormatAttribute const> fbAttributes, Attributes const& contextAttributes = {}) -> Expected;

    /// Creates a new headless (pbuffer-backed) OpenGL context owning its own X11 display connection and using default framebuffer attributes.
    /// \param contextAttributes OpenGL version, profile, and creation flags.
    /// \return Returns an expected containing the new OpenGL context or an error message.
    [[nodiscard]] static auto create(Attributes const& contextAttributes = {}) -> Expected;

    /// Context initialised from the current thread's global default OpenGL context (non-owning).
    Context();

    Context(Context const&) = delete;
    auto operator=(Context const&) -> Context& = delete;

    Context(Context&& rhs) noexcept;
    auto operator=(Context&& rhs) noexcept -> Context&;

    ~Context() = default;

    /// Makes this OpenGL context current on the calling thread.
    /// \return Returns the previously current OpenGL context (non-owning) on success, or an error message on failure.
    [[nodiscard]] auto enable() -> Expected;

    /// Clears the current OpenGL context on the calling thread.
    auto disable() -> void;

    /// Swaps the front and back buffers of the attached drawable.
    auto swapBuffers() -> void;

    /// Sets the vertical synchronisation swap interval (0 = disabled, 1 = sync to vertical retrace).
    /// \param interval The swap interval value to configure.
    /// \return An expected holding void on success or an error message on failure.
    [[nodiscard]] auto setSwapInterval(std::int32_t interval) -> conf::exp::expected<void, std::string>;

    /// Queries the current vertical synchronisation swap interval from GLX.
    /// \return An expected containing the swap interval value or an error message on failure.
    [[nodiscard]] auto swapInterval() const -> conf::exp::expected<std::int32_t, std::string>;

    /// Gets the X11 display connection handle associated with this context.
    [[nodiscard]] auto getDisplay() const noexcept -> DisplayHandle { return mDisplay; }

    /// Gets the GLX drawable handle (X11 Window or offscreen GLXPbuffer) associated with this context.
    [[nodiscard]] auto getDrawable() const noexcept -> DrawableHandle { return mDrawable; }

    /// Gets the owned offscreen GLX pbuffer handle for headless contexts, or 0 otherwise.
    [[nodiscard]] auto getPbuffer() const noexcept -> PbufferHandle { return mOwnedPbuffer.get(); }

    /// Gets the selected GLX framebuffer configuration handle.
    [[nodiscard]] auto getFBConfig() const noexcept -> FBConfigHandle { return mFBConfig; }

    /// Gets the underlying GLX OpenGL context handle.
    [[nodiscard]] auto getGL() const noexcept -> GLContextHandle { return mGLContext.get(); }

    /// Gets the owning X11 window handle when attached to a window, or std::nullopt otherwise.
    [[nodiscard]] auto getWindow() const noexcept -> std::optional<WindowHandle> { return mOwningWindow; }

private:
    friend class ContextTestFixture;

    [[nodiscard]] static auto createHeadless(DisplayHandle display,
                                             detail::DisplayResource&& ownedDisplay,
                                             std::span<PixelFormatAttribute const> fbAttributes,
                                             Attributes const& contextAttributes,
                                             GLContextHandle shareContext) -> Expected;

    explicit Context(std::optional<WindowHandle> window,
                     DisplayHandle display,
                     DrawableHandle drawable,
                     FBConfigHandle fbConfig,
                     int screen,
                     detail::DisplayResource&& ownedDisplay,
                     detail::PbufferResource&& ownedPbuffer,
                     detail::GLContextResource&& glContext) noexcept;

    std::optional<WindowHandle> mOwningWindow; ///< Optional X11 window owning the drawable (non-owning).
    DisplayHandle mDisplay = nullptr;          ///< Active X11 display connection (external or owned).
    DrawableHandle mDrawable = 0;              ///< Active GLX draw drawable (X11 Window or owned GLXPbuffer).
    DrawableHandle mReadDrawable = 0;          ///< Active GLX read drawable (usually identical to mDrawable).
    FBConfigHandle mFBConfig = nullptr;        ///< Selected GLX framebuffer configuration handle.
    int mScreen = 0;                           ///< X11 screen index associated with the drawable.
    detail::DisplayResource mOwnedDisplay;     ///< Owned X11 display connection for headless contexts (destroyed last).
    detail::PbufferResource mOwnedPbuffer;     ///< Owned GLX pbuffer drawable for headless contexts (destroyed second).
    detail::GLContextResource mGLContext;      ///< Managed GLX OpenGL context handle (destroyed first).
};

} // namespace morpheus::gfx::gl4::xgl
