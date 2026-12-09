#include <morpheus/gfx/gl4/xgl/detail/render_window.hpp>
#include <morpheus/gfx/gl4/xgl/render_window.hpp>

#include <utility>

#include <GL/glx.h>

namespace morpheus::gfx::gl4::xgl
{

static_assert(detail::kGlxDoublebuffer == GLX_DOUBLEBUFFER);
static_assert(detail::kGlxRedSize == GLX_RED_SIZE);
static_assert(detail::kGlxGreenSize == GLX_GREEN_SIZE);
static_assert(detail::kGlxBlueSize == GLX_BLUE_SIZE);
static_assert(detail::kGlxAlphaSize == GLX_ALPHA_SIZE);
static_assert(detail::kGlxDepthSize == GLX_DEPTH_SIZE);
static_assert(detail::kGlxStencilSize == GLX_STENCIL_SIZE);
static_assert(detail::kGlxXVisualType == GLX_X_VISUAL_TYPE);
static_assert(detail::kGlxTrueColor == GLX_TRUE_COLOR);
static_assert(detail::kGlxDrawableType == GLX_DRAWABLE_TYPE);
static_assert(detail::kGlxRenderType == GLX_RENDER_TYPE);
static_assert(detail::kGlxXRenderable == GLX_X_RENDERABLE);
static_assert(detail::kGlxWindowBit == GLX_WINDOW_BIT);
static_assert(detail::kGlxRgbaBit == GLX_RGBA_BIT);
static_assert(detail::kGlxSampleBuffers == GLX_SAMPLE_BUFFERS);
static_assert(detail::kGlxSamples == GLX_SAMPLES);
static_assert(detail::kGlxTrue == True);
static_assert(detail::kGlxNone == None);

auto RenderWindow::attachContext(gfx::x11::RenderWindow&& window,
                                 std::span<Context::PixelFormatAttribute const> const fbAttributes,
                                 Context::Attributes const& contextAttributes,
                                 Context::GLContextHandle shareContext) -> Expected
{
    auto contextResult = Context::create(window.getDisplay(), window.getHandle(), fbAttributes, contextAttributes, shareContext);
    if (!contextResult)
    {
        return conf::exp::unexpected(std::move(contextResult).error());
    }

    return Expected(RenderWindow(std::move(window), std::move(contextResult).value()));
}

RenderWindow::RenderWindow(gfx::x11::RenderWindow&& window, Context&& context) noexcept
    : mWindow(std::move(window))
    , mContext(std::move(context))
{}

auto RenderWindow::operator=(RenderWindow&& rhs) noexcept -> RenderWindow&
{
    if (this != &rhs)
    {
        // Destroy or replace the GLX OpenGL context before releasing the old X11 window and display
        // so glXDestroyContext executes while its owning X11 connection and drawable are still valid.
        mContext = std::move(rhs.mContext);
        mWindow = std::move(rhs.mWindow);
    }
    return *this;
}

auto RenderWindow::create(Config const& config, Context::Attributes const& contextAttributes) -> Expected
{
    auto const fbAttributes = detail::buildFBConfigAttributes(config);
    return create(config, fbAttributes, contextAttributes);
}

auto RenderWindow::create(Config const& config, std::span<Context::PixelFormatAttribute const> const fbAttributes, Context::Attributes const& contextAttributes)
    -> Expected
{
    auto windowResult = gfx::x11::RenderWindow::create(config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    return attachContext(std::move(windowResult).value(), fbAttributes, contextAttributes, nullptr);
}

auto RenderWindow::create(DisplayHandle display,
                          WindowHandle const window,
                          Config const& config,
                          Context::Attributes const& contextAttributes,
                          Context::GLContextHandle shareContext) -> Expected
{
    auto const fbAttributes = detail::buildFBConfigAttributes(config);
    auto windowResult = gfx::x11::RenderWindow::create(display, window, config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    return attachContext(std::move(windowResult).value(), fbAttributes, contextAttributes, shareContext);
}

auto RenderWindow::create(DisplayHandle display,
                          WindowHandle const window,
                          std::span<Context::PixelFormatAttribute const> const fbAttributes,
                          Context::Attributes const& contextAttributes,
                          Context::GLContextHandle shareContext) -> Expected
{
    auto windowResult = gfx::x11::RenderWindow::create(display, window);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    return attachContext(std::move(windowResult).value(), fbAttributes, contextAttributes, shareContext);
}

auto RenderWindow::resize() -> void
{
    mWindow.resize();
}

auto RenderWindow::swapBuffers() -> void
{
    mContext.swapBuffers();
}

auto RenderWindow::setVSync(bool const enabled) -> conf::exp::expected<void, std::string>
{
    return mContext.setSwapInterval(enabled ? 1 : 0);
}

auto RenderWindow::vsync() const -> conf::exp::expected<bool, std::string>
{
    auto interval = mContext.swapInterval();
    if (!interval)
    {
        return conf::exp::unexpected(std::move(interval).error());
    }
    return interval.value() != 0; // LCOV_EXCL_LINE
}

} // namespace morpheus::gfx::gl4::xgl
