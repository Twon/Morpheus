#include <morpheus/gfx/gl4/agl/detail/render_window.hpp>
#include <morpheus/gfx/gl4/agl/render_window.hpp>

#include <utility>

namespace morpheus::gfx::gl4::agl
{

namespace
{

[[nodiscard]] auto attachContextToWindow(gfx::macos::RenderWindow&& window,
                                         std::span<Context::PixelFormatAttribute const> const attributes,
                                         CGLContextObj const shareContext,
                                         auto&& constructWindow) -> RenderWindow::Expected
{
    auto contextResult = Context::create(window.getHandle(), attributes, shareContext);
    if (!contextResult)
    {
        return conf::exp::unexpected(std::move(contextResult).error());
    }

    return constructWindow(std::move(window), std::move(contextResult).value());
}

} // namespace

RenderWindow::RenderWindow(gfx::macos::RenderWindow&& window, Context&& context) noexcept
    : mWindow(std::move(window))
    , mContext(std::move(context))
{}

auto RenderWindow::operator=(RenderWindow&& rhs) noexcept -> RenderWindow&
{
    if (this != &rhs)
    {
        // Destroy or replace the OpenGL context before releasing the old Cocoa window so
        // NSOpenGLContext::clearDrawable executes while the old content view is still alive.
        mContext = std::move(rhs.mContext);
        mWindow = std::move(rhs.mWindow);
    }
    return *this;
}

auto RenderWindow::create(Config const& config, CGLContextObj const shareContext) -> Expected
{
    auto const attributes = detail::buildPixelFormatAttributes(config);
    return create(config, attributes, shareContext);
}

auto RenderWindow::create(Config const& config, std::span<Context::PixelFormatAttribute const> const attributes, CGLContextObj const shareContext) -> Expected
{
    auto windowResult = gfx::macos::RenderWindow::create(config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    return attachContextToWindow(std::move(windowResult).value(),
                                 attributes,
                                 shareContext,
                                 [](gfx::macos::RenderWindow&& window, Context&& context)
                                 { return Expected(RenderWindow(std::move(window), std::move(context))); });
}

auto RenderWindow::attach(WindowHandle const handle, Config const& config, CGLContextObj const shareContext) -> Expected
{
    auto const attributes = detail::buildPixelFormatAttributes(config);
    auto windowResult = gfx::macos::RenderWindow::attach(handle, config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    return attachContextToWindow(std::move(windowResult).value(),
                                 attributes,
                                 shareContext,
                                 [](gfx::macos::RenderWindow&& window, Context&& context)
                                 { return Expected(RenderWindow(std::move(window), std::move(context))); });
}

auto RenderWindow::attach(WindowHandle const handle, std::span<Context::PixelFormatAttribute const> const attributes, CGLContextObj const shareContext)
    -> Expected
{
    auto windowResult = gfx::macos::RenderWindow::attach(handle);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    return attachContextToWindow(std::move(windowResult).value(),
                                 attributes,
                                 shareContext,
                                 [](gfx::macos::RenderWindow&& window, Context&& context)
                                 { return Expected(RenderWindow(std::move(window), std::move(context))); });
}

void RenderWindow::resize()
{
    mWindow.resize();
    mContext.update();
}

void RenderWindow::close() noexcept
{
    bool const isExternallyAttached = !mWindow.ownsHandle() && mWindow.getHandle() != WindowHandle{};
    if (isExternallyAttached)
    {
        return;
    }

    mContext.detachDrawable();
    mWindow.close();
}

void RenderWindow::swapBuffers()
{
    mContext.flushBuffer();
}

auto RenderWindow::setVSync(bool const enabled) -> conf::exp::expected<void, std::string>
{
    return mContext.setSwapInterval(enabled ? 1 : 0);
}

auto RenderWindow::vsync() const -> conf::exp::expected<bool, std::string>
{
    return mContext.swapInterval().transform([](std::int32_t const interval) { return interval != 0; });
}

} // namespace morpheus::gfx::gl4::agl
