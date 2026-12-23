#pragma once

#include "morpheus/core/conformance/expected.hpp"
#include "morpheus/gfx/gl4/prerequisites.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace morpheus::gfx::gl4::wgl
{

namespace detail
{

/// \struct ReleaseResources
///     Allows std::unique_ptr handles to override the expect pointer type and to define a lambda to execute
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
///     Defines a type for wrapping a resource and calling clean up.
/// \note
///     Depending on the resource definition operator*() and operator->() may not make sense for the type and fail
///     to compile. In such cases default to using the get() method instead.
template <typename T>
using ResourceWrapper = std::unique_ptr<T, ReleaseResources<T>>;

/// \typedef DeviceContext
///     Rule of zero managed device context.
using DeviceContext = ResourceWrapper<HDC>;

/// \typedef GLContext
///     Rule of zero managed OpenGL context.
using GLContext = ResourceWrapper<HGLRC>;

} // namespace detail

/// \class Context
///     The Context type stores all of the required Windows resources for the OpenGL context via rule of zero types.
class Context
{
public:
    /// Expected result type for the Context creation function.
    using Expected = conf::exp::expected<Context, std::string>;

    /// Creates a new OpenGL context for the given window.
    /// \param window The window to create the OpenGL context for.
    /// \param pfd The pixel format descriptor to choose and set when the window has no configured pixel format yet.
    /// \note Win32 permits setting a window's pixel format only once. If the window already has a configured pixel
    ///     format, \p pfd is ignored and the existing pixel format is reused as-is.
    /// \return Returns an expected containing the new OpenGL context or an error message.
    static auto create(HWND const window, PIXELFORMATDESCRIPTOR const& pfd) -> Expected;

    /// Context initialised from the global default.
    Context();

    Context(Context const&) = delete;
    Context& operator=(Context const&) = delete;

    Context(Context&&) noexcept = default;
    Context& operator=(Context&&) noexcept;

    ~Context() = default;

    auto enable() -> Expected;
    auto disable() -> void;

    /// Detaches and releases the OpenGL context and device context bound to the owning HWND.
    auto detachDrawable() noexcept -> void;

    /// Gets the current OpenGL device context handle.
    auto getDC() const noexcept { return mDeviceContext.get(); }

    /// Gets the current OpenGL context handle.
    auto getGL() const noexcept { return mGLContext.get(); }

private:
    friend class ContextTestFixture;

    using DeviceContext = detail::DeviceContext;
    using GLContext = detail::GLContext;

    explicit Context(HWND const window, DeviceContext&& hdc, GLContext&& hglrc) noexcept;

    std::optional<HWND> mOwningWindow; /// Window owning the context.
    DeviceContext mDeviceContext;      /// The windows device context handle.
    GLContext mGLContext;              /// The OpenGL context handle.
};

} // namespace morpheus::gfx::gl4::wgl
