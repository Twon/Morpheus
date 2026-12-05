#include <morpheus/core/conformance/format.hpp>
#include <morpheus/gfx/gl4/agl/context.hpp>
#include <morpheus/gfx/gl4/agl/verify.hpp>
#include <morpheus/gfx/gl4/prerequisites.hpp>

#import <Cocoa/Cocoa.h>

#include <boost/dll/shared_library.hpp>

#include <system_error>
#include <utility>
#include <vector>

namespace morpheus::gfx::gl4::agl
{

namespace
{

template <typename T> using AGLExpected = conf::exp::expected<T, std::string>;

auto choosePixelFormat(std::span<Context::PixelFormatAttribute const> const attributes) -> AGLExpected<CGLPixelFormatObj>
{
    static_assert(sizeof(Context::PixelFormatAttribute) == sizeof(CGLPixelFormatAttribute));
    static_assert(alignof(Context::PixelFormatAttribute) == alignof(CGLPixelFormatAttribute));

    if (attributes.empty())
    {
        return conf::exp::unexpected(std::string{"Failed to choose pixel format: attribute list is empty"});
    }

    std::vector<Context::PixelFormatAttribute> terminatedAttributes;
    Context::PixelFormatAttribute const* attribsPtr = attributes.data();
    if (attributes.back() != Context::PixelFormatAttribute{0})
    {
        terminatedAttributes.reserve(attributes.size() + 1u);
        terminatedAttributes.assign(attributes.begin(), attributes.end());
        terminatedAttributes.push_back(Context::PixelFormatAttribute{0});
        attribsPtr = terminatedAttributes.data();
    }

    CGLPixelFormatObj pixelFormat = nullptr;
    GLint numPixelFormats = 0;
    auto const* const cglAttributes = reinterpret_cast<CGLPixelFormatAttribute const*>(attribsPtr);
    if (CGLError const error = CGLChoosePixelFormat(cglAttributes, &pixelFormat, &numPixelFormats); error != kCGLNoError)
    {
        return conf::exp::unexpected(conf::fmt::format("Failed to choose pixel format: {}", getErrorMessage(error)));
    }

    if (pixelFormat == nullptr || numPixelFormats == 0)
    {
        return conf::exp::unexpected(std::string{"Failed to choose pixel format: no matching pixel format found"});
    }

    return pixelFormat;
}

auto createCGLContext(CGLPixelFormatObj const pixelFormat, CGLContextObj const shareContext) -> AGLExpected<CGLContextObj>
{
    CGLContextObj glContext = nullptr;
    if (CGLError const error = CGLCreateContext(pixelFormat, shareContext, &glContext); error != kCGLNoError)
    {
        return conf::exp::unexpected(conf::fmt::format("Failed to create OpenGL context: {}", getErrorMessage(error)));
    }

    if (glContext == nullptr)
    {
        return conf::exp::unexpected(std::string{"Failed to create OpenGL context: null context returned"});
    }

    return glContext;
}

auto attachToWindow(Context::WindowHandle const window, CGLContextObj const glContext) -> AGLExpected<Context::NativeContextHandle>
{
    @autoreleasepool
    {
        id const nsHandle = static_cast<id>(window);
        NSView* targetView = nil;
        if ([nsHandle isKindOfClass:[NSWindow class]])
        {
            targetView = [static_cast<NSWindow*>(nsHandle) contentView];
        }
        else if ([nsHandle isKindOfClass:[NSView class]])
        {
            targetView = static_cast<NSView*>(nsHandle);
        }
        else
        {
            return conf::exp::unexpected(std::string{"Failed to attach OpenGL context: window handle must be an NSWindow or NSView"});
        }

        if (targetView == nil)
        {
            return conf::exp::unexpected(std::string{"Failed to attach OpenGL context: target window has no content view"});
        }

        NSOpenGLContext* const nsContext = [[NSOpenGLContext alloc] initWithCGLContextObj:glContext];
        if (nsContext == nil)
        {
            return conf::exp::unexpected(std::string{"Failed to create NSOpenGLContext from CGLContextObj"});
        }

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        [nsContext setView:targetView];
#pragma clang diagnostic pop
        return static_cast<Context::NativeContextHandle>(nsContext);
    }
}

auto initializeGlBinding() -> void
{
    auto const resolveProcAddress = [](char const* const name) -> glbinding::ProcAddress {
        static boost::dll::shared_library const openglFramework = [] {
            std::error_code ec;
            boost::dll::shared_library library;
            library.load("/System/Library/Frameworks/OpenGL.framework/Versions/Current/OpenGL", boost::dll::load_mode::rtld_lazy, ec);
            return library;
        }();
        if (!openglFramework.is_loaded() || !openglFramework.has(name))
        {
            return nullptr;
        }
        return &openglFramework.get<void()>(name);
    };
    glbinding::initialize(resolveProcAddress, false);
}

} // namespace

auto Context::create(WindowHandle const window, std::span<PixelFormatAttribute const> const attributes, CGLContextObj const shareContext) -> Expected
{
    auto pixelFormatResult = choosePixelFormat(attributes);
    if (!pixelFormatResult)
    {
        return conf::exp::unexpected(std::move(pixelFormatResult).error());
    }

    PixelFormat pixelFormat(pixelFormatResult.value(), {[](CGLPixelFormatObj const pf) { CGLReleasePixelFormat(pf); }});

    auto glContextResult = createCGLContext(pixelFormat.get(), shareContext);
    if (!glContextResult)
    {
        return conf::exp::unexpected(std::move(glContextResult).error());
    }

    GLContext glContext(glContextResult.value(), {[](CGLContextObj const ctx) {
                            if (CGLGetCurrentContext() == ctx)
                            {
                                @autoreleasepool
                                {
                                    [NSOpenGLContext clearCurrentContext];
                                }
                                CGLSetCurrentContext(nullptr);
                            }
                            CGLReleaseContext(ctx);
                        }});

    NativeContext nativeContext(nullptr, {});
    std::optional<WindowHandle> owningWindow;
    if (window != nullptr)
    {
        auto nativeResult = attachToWindow(window, glContext.get());
        if (!nativeResult)
        {
            return conf::exp::unexpected(std::move(nativeResult).error());
        }

        owningWindow = window;
        nativeContext = NativeContext(nativeResult.value(), {[](NativeContextHandle const handle) {
                                          @autoreleasepool
                                          {
                                              auto* const nsContext = static_cast<NSOpenGLContext*>(handle);
                                              if ([NSOpenGLContext currentContext] == nsContext)
                                              {
                                                  [NSOpenGLContext clearCurrentContext];
                                              }
                                              [nsContext clearDrawable];
                                              [nsContext release];
                                          }
                                      }});
    }

    initializeGlBinding();
    return Context(owningWindow, std::move(pixelFormat), std::move(glContext), std::move(nativeContext));
}

auto Context::create(std::span<PixelFormatAttribute const> const attributes, CGLContextObj const shareContext) -> Expected
{
    return create(nullptr, attributes, shareContext);
}

Context::Context(std::optional<WindowHandle> const window, PixelFormat pixelFormat, GLContext glContext, NativeContext nativeContext)
    : mOwningWindow(window)
    , mPixelFormat(std::move(pixelFormat))
    , mGLContext(std::move(glContext))
    , mNativeContext(std::move(nativeContext))
{}

Context::Context()
    : mPixelFormat(nullptr, {[](CGLPixelFormatObj) {}})
    , mGLContext(nullptr, {[](CGLContextObj) {}})
    , mNativeContext(nullptr, {[](NativeContextHandle) {}})
{
    CGLContextObj const currentGL = CGLGetCurrentContext();
    CGLPixelFormatObj const currentPixelFormat = currentGL ? CGLGetPixelFormat(currentGL) : nullptr;
    mPixelFormat = PixelFormat(currentPixelFormat, {[](CGLPixelFormatObj) {}});
    mGLContext = GLContext(currentGL, {[](CGLContextObj) {}});

    @autoreleasepool
    {
        NSOpenGLContext* const currentNS = [NSOpenGLContext currentContext];
        if (currentNS != nil && [currentNS CGLContextObj] == currentGL)
        {
            mNativeContext = NativeContext(static_cast<NativeContextHandle>(currentNS), {[](NativeContextHandle) {}});
        }
    }
}

auto Context::enable() -> Expected
{
    Context currentContext{};
    if (mGLContext.get() == nullptr)
    {
        @autoreleasepool
        {
            [NSOpenGLContext clearCurrentContext];
        }
        if (CGLError const error = CGLSetCurrentContext(nullptr); error != kCGLNoError)
        {
            return conf::exp::unexpected(conf::fmt::format("Failed to clear current OpenGL context: {}", getErrorMessage(error)));
        }
        return currentContext;
    }

    if (CGLError const error = CGLSetCurrentContext(mGLContext.get()); error != kCGLNoError)
    {
        return conf::exp::unexpected(conf::fmt::format("Failed to make OpenGL context current: {}", getErrorMessage(error)));
    }

    if (mNativeContext)
    {
        @autoreleasepool
        {
            [static_cast<NSOpenGLContext*>(mNativeContext.get()) makeCurrentContext];
        }
    }

    return currentContext;
}

void Context::disable()
{
    @autoreleasepool
    {
        [NSOpenGLContext clearCurrentContext];
    }
    MORPHEUS_AGL_VERIFY(CGLSetCurrentContext(nullptr));
}

void Context::flushBuffer()
{
    if (mNativeContext)
    {
        @autoreleasepool
        {
            [static_cast<NSOpenGLContext*>(mNativeContext.get()) flushBuffer];
        }
        return;
    }

    if (mGLContext)
    {
        CGLFlushDrawable(mGLContext.get());
    }
}

void Context::update()
{
    if (mNativeContext)
    {
        @autoreleasepool
        {
            [static_cast<NSOpenGLContext*>(mNativeContext.get()) update];
        }
        return;
    }

    if (mGLContext)
    {
        CGLUpdateContext(mGLContext.get());
    }
}

auto Context::setSwapInterval(std::int32_t const interval) -> conf::exp::expected<void, std::string>
{
    if (!mGLContext)
    {
        return conf::exp::unexpected(std::string{"Failed to set swap interval: OpenGL context is not initialised"});
    }

    GLint const value = static_cast<GLint>(interval);
    if (CGLError const error = CGLSetParameter(mGLContext.get(), kCGLCPSwapInterval, &value); error != kCGLNoError)
    {
        return conf::exp::unexpected(conf::fmt::format("Failed to set swap interval: {}", getErrorMessage(error)));
    }
    return {};
}

auto Context::swapInterval() const -> conf::exp::expected<std::int32_t, std::string>
{
    if (!mGLContext)
    {
        return conf::exp::unexpected(std::string{"Failed to query swap interval: OpenGL context is not initialised"});
    }

    GLint value = 0;
    if (CGLError const error = CGLGetParameter(mGLContext.get(), kCGLCPSwapInterval, &value); error != kCGLNoError)
    {
        return conf::exp::unexpected(conf::fmt::format("Failed to query swap interval: {}", getErrorMessage(error)));
    }
    return static_cast<std::int32_t>(value);
}

} // namespace morpheus::gfx::gl4::agl
