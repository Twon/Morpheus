#include <morpheus/gfx/gl4/wgl/render_window.hpp>

#include <utility>

namespace morpheus::gfx::gl4::wgl
{

namespace
{

auto calculatePixelFormatDescriptor(RenderWindow::Config const& config)
{
    ::PIXELFORMATDESCRIPTOR pxlFmtDescriptor{
        .nSize = sizeof(PIXELFORMATDESCRIPTOR),
        .nVersion = 1,
        .dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER | PFD_GENERIC_ACCELERATED,
        .iPixelType = PFD_TYPE_RGBA,
        .cColorBits = static_cast<BYTE>((config.colourDepth > 16) ? 24 : config.colourDepth), // Allow the user to select colour depth
        .cAlphaBits = static_cast<BYTE>((config.colourDepth > 16) ? 8 : 0),
        .cDepthBits = 24,
        .cStencilBits = 8,
        .iLayerType = PFD_MAIN_PLANE};
    return pxlFmtDescriptor;
}

} // namespace

RenderWindow::RenderWindow(gfx::win32::RenderWindow&& window, Context&& context) noexcept
    : mWindow(std::move(window))
    , mContext(std::move(context))
{}

RenderWindow::RenderWindow(RenderWindow&& rhs) noexcept
    : mWindow(std::move(rhs.mWindow))
    , mContext(std::move(rhs.mContext))
{}

auto RenderWindow::operator=(RenderWindow&& rhs) noexcept -> RenderWindow&
{
    if (this != &rhs)
    {
        // Destroy or replace the OpenGL context before releasing the old Win32 window so
        // wglDeleteContext and ReleaseDC execute while the old HWND is still alive.
        mContext = std::move(rhs.mContext);
        mWindow = std::move(rhs.mWindow);
    }
    return *this;
}

auto RenderWindow::create(Config const& config) -> conf::exp::expected<RenderWindow, std::string>
{
    auto windowResult = gfx::win32::RenderWindow::create(config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    auto contextResult = Context::create(windowResult.value().getHandle(), calculatePixelFormatDescriptor(config));
    if (!contextResult)
    {
        return conf::exp::unexpected(std::move(contextResult).error());
    }

    return conf::exp::expected<RenderWindow, std::string>{RenderWindow(std::move(windowResult).value(), std::move(contextResult).value())};
}

auto RenderWindow::create(Config const& config) -> Expected
{
    auto windowResult = gfx::win32::RenderWindow::create(config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    auto contextResult = Context::create(windowResult->getHandle(), calculatePixelFormatDescriptor(config));
    if (!contextResult)
    {
        return conf::exp::unexpected(std::move(contextResult).error());
    }

    return Expected(RenderWindow(std::move(windowResult).value(), std::move(contextResult).value()));
}

auto RenderWindow::create(WindowHandle const handle, Config const& config) -> Expected
{
    auto windowResult = gfx::win32::RenderWindow::create(handle, config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    auto contextResult = Context::create(windowResult->getHandle(), calculatePixelFormatDescriptor(config));
    if (!contextResult)
    {
        return conf::exp::unexpected(std::move(contextResult).error());
    }

    return Expected(RenderWindow(std::move(windowResult).value(), std::move(contextResult).value()));
}

} // namespace morpheus::gfx::gl4::wgl
