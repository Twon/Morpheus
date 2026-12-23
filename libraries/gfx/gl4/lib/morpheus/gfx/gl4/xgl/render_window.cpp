#include <morpheus/core/conformance/format.hpp>
#include <morpheus/gfx/gl4/xgl/detail/context.hpp>
#include <morpheus/gfx/gl4/xgl/detail/render_window.hpp>
#include <morpheus/gfx/gl4/xgl/render_window.hpp>
#include <morpheus/gfx/platform/x11/primitives.hpp>

#include <array>
#include <cstddef>
#include <string>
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

namespace
{

constexpr int kMinGlxMajorVersion = 1;
constexpr int kMinGlxMinorVersion = 3;

struct SelectedVisual
{
    int screen = 0;
    gfx::x11::VisualID visualId = 0ul;
};

[[nodiscard]] auto chooseWindowVisual(::Display* const display, std::span<Context::PixelFormatAttribute const> const fbAttributes)
    -> conf::exp::expected<SelectedVisual, std::string>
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

    auto normalised = detail::normaliseFBConfigAttributes(fbAttributes);
    if (!normalised)
    {
        return conf::exp::unexpected(std::move(normalised).error());
    }

    int const screen = DefaultScreen(display);
    int numConfigs = 0;
    gfx::x11::XFreePtr<::GLXFBConfig> const configs(glXChooseFBConfig(display, screen, normalised.value().data(), &numConfigs));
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
            continue; // LCOV_EXCL_LINE
        }

        gfx::x11::XFreePtr<::XVisualInfo> const visualInfo(glXGetVisualFromFBConfig(display, candidate));
        if (visualInfo && visualInfo->visual != nullptr)
        {
            return SelectedVisual{
                .screen = visualInfo->screen,
                .visualId = visualInfo->visualid,
            };
        }
    }

    // LCOV_EXCL_START
    return conf::exp::unexpected(std::string{"Failed to choose GLX framebuffer configuration: no window-capable FBConfig with an X11 visual found"});
    // LCOV_EXCL_STOP
}

} // namespace

auto RenderWindow::attachContext(gfx::x11::RenderWindow&& window,
                                 std::span<Context::PixelFormatAttribute const> const fbAttributes,
                                 Context::Attributes const& contextAttributes,
                                 Context::GLContextHandle shareContext,
                                 bool const allowRelaxedFallback) -> Expected
{
    auto contextResult = Context::create(window.getDisplay(), window.getHandle(), fbAttributes, contextAttributes, shareContext);
    if (!contextResult && allowRelaxedFallback)
    {
        // External X11 windows (e.g. SDL/GTK/Qt) may use a visual whose GLX FBConfig does not match
        // default depth/stencil/double-buffer requirements; retry with minimal window-capable RGBA attributes
        // while still matching the window's exact X11 VisualID.
        static constexpr std::array<Context::PixelFormatAttribute, 7> kRelaxedExternalFBAttributes{
            GLX_X_RENDERABLE,
            True,
            GLX_DRAWABLE_TYPE,
            GLX_WINDOW_BIT,
            GLX_RENDER_TYPE,
            GLX_RGBA_BIT,
            None,
        };
        auto relaxedResult = Context::create(window.getDisplay(), window.getHandle(), kRelaxedExternalFBAttributes, contextAttributes, shareContext);
        if (relaxedResult)
        {
            contextResult = std::move(relaxedResult);
        }
    }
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
    auto displayResult = gfx::x11::makeDisplay();
    if (!displayResult)
    {
        return conf::exp::unexpected(std::move(displayResult).error()); // LCOV_EXCL_LINE
    }

    auto visualResult = chooseWindowVisual(displayResult.value().get(), fbAttributes);
    if (!visualResult)
    {
        return conf::exp::unexpected(std::move(visualResult).error());
    }

    auto windowResult = gfx::x11::RenderWindow::create(std::move(displayResult).value(), config, visualResult.value().screen, visualResult.value().visualId);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    return attachContext(std::move(windowResult).value(), fbAttributes, contextAttributes, nullptr);
}

auto RenderWindow::attach(WindowHandle const window, Config const& config, Context::Attributes const& contextAttributes) -> Expected
{
    auto const fbAttributes = detail::buildFBConfigAttributes(config);
    auto windowResult = gfx::x11::RenderWindow::attach(window, config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    return attachContext(std::move(windowResult).value(), fbAttributes, contextAttributes, nullptr, true);
}

auto RenderWindow::attach(WindowHandle const window,
                          std::span<Context::PixelFormatAttribute const> const fbAttributes,
                          Context::Attributes const& contextAttributes) -> Expected
{
    auto windowResult = gfx::x11::RenderWindow::attach(window);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    return attachContext(std::move(windowResult).value(), fbAttributes, contextAttributes, nullptr);
}

auto RenderWindow::attach(DisplayHandle display,
                          WindowHandle const window,
                          Config const& config,
                          Context::Attributes const& contextAttributes,
                          Context::GLContextHandle shareContext) -> Expected
{
    auto const fbAttributes = detail::buildFBConfigAttributes(config);
    auto windowResult = gfx::x11::RenderWindow::attach(display, window, config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    return attachContext(std::move(windowResult).value(), fbAttributes, contextAttributes, shareContext, true);
}

auto RenderWindow::attach(DisplayHandle display,
                          WindowHandle const window,
                          std::span<Context::PixelFormatAttribute const> const fbAttributes,
                          Context::Attributes const& contextAttributes,
                          Context::GLContextHandle shareContext) -> Expected
{
    auto windowResult = gfx::x11::RenderWindow::attach(display, window);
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

auto RenderWindow::close() noexcept -> void
{
    mWindow.close();
    if (bool const nativeWindowWasOwned = mWindow.getHandle() == WindowHandle{})
    {
        mContext.detachDrawable();
    }
}

auto RenderWindow::onNativeWindowDestroyed() noexcept -> void
{
    mWindow.onNativeWindowDestroyed();
    if (bool const nativeWindowWasOwned = mWindow.getHandle() == WindowHandle{})
    {
        mContext.detachDrawable();
    }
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
