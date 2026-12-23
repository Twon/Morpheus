#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/gl4/prerequisites.hpp>
#include <morpheus/gfx/platform/macos/render_window.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <type_traits>

namespace morpheus::gfx::gl4::agl
{

/// \class Context
///     The Context type stores all of the required Apple macOS resources for the OpenGL context via rule of zero types.
class Context
{
public:
    /// Expected result type for the Context creation and activation functions.
    using Expected = conf::exp::expected<Context, std::string>;

    /// Opaque Cocoa window or view handle (NSWindow* or NSView*).
    using WindowHandle = gfx::macos::RenderWindow::WindowHandle;

    /// Opaque Cocoa OpenGL context handle (NSOpenGLContext*).
    using NativeContextHandle = void*;

    /// Underlying integer type for CGL pixel format attribute lists.
    /// \note CGL pixel format lists mix CGLPixelFormatAttribute keys with integer and profile values
    ///     (such as kCGLOGLPVersion_GL4_Core = 0x4100) that exceed the C++ enum value range of _CGLPixelFormatAttribute.
    using PixelFormatAttribute = std::underlying_type_t<CGLPixelFormatAttribute>;

    /// Creates a new OpenGL context attached to a Cocoa window or view.
    /// \param window The Cocoa window (NSWindow*) or view (NSView*) handle to attach the context to, or nullptr for a headless context.
    /// \param attributes The CGL pixel format attribute list (null-termination is ensured automatically if omitted).
    /// \param shareContext Optional existing CGL context to share OpenGL resources with.
    /// \return Returns an expected containing the new OpenGL context or an error message.
    [[nodiscard]] static auto
    create(WindowHandle const window, std::span<PixelFormatAttribute const> const attributes, CGLContextObj const shareContext = nullptr) -> Expected;

    /// Creates a new headless OpenGL context without an attached window.
    /// \param attributes The CGL pixel format attribute list (null-termination is ensured automatically if omitted).
    /// \param shareContext Optional existing CGL context to share OpenGL resources with.
    /// \return Returns an expected containing the new OpenGL context or an error message.
    [[nodiscard]] static auto create(std::span<PixelFormatAttribute const> const attributes, CGLContextObj const shareContext = nullptr) -> Expected;

    /// Context initialised from the current thread's global default OpenGL context (non-owning).
    Context();

    Context(Context const&) = delete;
    Context& operator=(Context const&) = delete;

    Context(Context&&) = default;
    Context& operator=(Context&&) = default;

    /// Makes this OpenGL context current on the calling thread.
    /// \return Returns the previously current OpenGL context on success, or an error message on failure.
    [[nodiscard]] auto enable() -> Expected;

    /// Clears the current OpenGL context on the calling thread.
    auto disable() -> void;

    /// Swaps the front and back buffers for the attached drawable, or flushes the CGL drawable if headless.
    auto flushBuffer() -> void;

    /// Updates the attached OpenGL drawable state (for example after resizing or moving the host view/window).
    auto update() -> void;

    /// Detaches any Cocoa drawable bound to this context without destroying the underlying CGL context.
    auto detachDrawable() noexcept -> void;

    /// Sets the vertical synchronisation swap interval (0 = disabled, 1 = sync to vertical retrace).
    /// \param interval The swap interval value to configure.
    /// \return An expected holding void on success or an error message on failure.
    [[nodiscard]] auto setSwapInterval(std::int32_t interval) -> conf::exp::expected<void, std::string>;

    /// Queries the current vertical synchronisation swap interval from the CGL context.
    /// \return An expected containing the swap interval value or an error message on failure.
    [[nodiscard]] auto swapInterval() const -> conf::exp::expected<std::int32_t, std::string>;

    /// Gets the current CGL pixel format handle.
    [[nodiscard]] auto getPixelFormat() const noexcept -> CGLPixelFormatObj { return mPixelFormat.get(); }

    /// Gets the current CGL OpenGL context handle.
    [[nodiscard]] auto getGL() const noexcept -> CGLContextObj { return mGLContext.get(); }

    /// Gets the underlying Cocoa NSOpenGLContext handle when attached to a window or view, or nullptr otherwise.
    [[nodiscard]] auto getNativeContext() const noexcept -> NativeContextHandle { return mNativeContext.get(); }

private:
    /// \struct ReleaseResources
    ///     Allows std::unique_ptr handles to override the expected pointer type and to define a lambda to execute
    ///     clean-up.
    template <typename T>
    struct ReleaseResources
    {
        using pointer = T;
        std::function<void(pointer)> releaser;
        void operator()(pointer const handle) const
        {
            if (releaser)
            {
                releaser(handle);
            }
        }
    };

    /// \typedef ResourceWrapper
    ///     Defines a type for wrapping a resource and calling clean-up.
    /// \note
    ///     Depending on the resource definition operator*() and operator->() may not make sense for the type and fail
    ///     to compile. In such cases default to using the get() method instead.
    template <typename T>
    using ResourceWrapper = std::unique_ptr<T, ReleaseResources<T>>;

    /// \typedef PixelFormat
    ///     Rule of zero managed CGL pixel format.
    using PixelFormat = ResourceWrapper<CGLPixelFormatObj>;

    /// \typedef GLContext
    ///     Rule of zero managed CGL OpenGL context.
    using GLContext = ResourceWrapper<CGLContextObj>;

    /// \typedef NativeContext
    ///     Rule of zero managed Cocoa NSOpenGLContext handle.
    using NativeContext = ResourceWrapper<NativeContextHandle>;

    explicit Context(std::optional<WindowHandle> const window, PixelFormat pixelFormat, GLContext glContext, NativeContext nativeContext);

    std::optional<WindowHandle> mOwningWindow; /// Optional Cocoa window or view owning the drawable.
    PixelFormat mPixelFormat;                  /// The CGL pixel format handle.
    GLContext mGLContext;                      /// The CGL OpenGL context handle.
    NativeContext mNativeContext;              /// Optional Cocoa NSOpenGLContext wrapper (destroyed first).
};

} // namespace morpheus::gfx::gl4::agl
