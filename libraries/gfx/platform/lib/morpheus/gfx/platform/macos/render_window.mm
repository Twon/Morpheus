#include <morpheus/gfx/platform/macos/application_delegate.h>
#include <morpheus/gfx/platform/macos/detail/monitor.hpp>
#include <morpheus/gfx/platform/macos/render_window.hpp>

#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace morpheus::gfx::macos
{

namespace
{

[[nodiscard]] auto clampToUint16(CGFloat const value) noexcept -> std::uint16_t
{
    if (value <= 0.0)
    {
        return 0u;
    }
    auto const maxVal = static_cast<CGFloat>(std::numeric_limits<std::uint16_t>::max());
    return static_cast<std::uint16_t>(std::min(std::round(value), maxVal));
}

[[nodiscard]] auto clampToUint32(double const value) noexcept -> std::uint32_t
{
    if (value <= 0.0)
    {
        return 0u;
    }
    auto const maxVal = static_cast<double>(std::numeric_limits<std::uint32_t>::max());
    return static_cast<std::uint32_t>(std::min(std::round(value), maxVal));
}

[[nodiscard]] auto findTargetScreen(std::optional<Monitor> const& requestedMonitor) -> NSScreen*
{
    NSArray<NSScreen*>* screens = [NSScreen screens];
    if (requestedMonitor.has_value())
    {
        for (NSScreen* screen in screens)
        {
            NSNumber* screenNumber = screen.deviceDescription[@"NSScreenNumber"];
            if (screenNumber != nil)
            {
                auto const displayId = static_cast<CGDirectDisplayID>([screenNumber unsignedIntValue]);
                if (detail::formatDisplayName(displayId) == requestedMonitor->name())
                {
                    return screen;
                }
            }
        }
        return nil;
    }

    if (screens.count > 0)
    {
        return [screens firstObject];
    }
    return [NSScreen mainScreen];
}

[[nodiscard]] auto monitorFromScreen(NSScreen* const screen) -> std::optional<Monitor>
{
    if (screen == nil)
    {
        return std::nullopt;
    }

    NSNumber* screenNumber = screen.deviceDescription[@"NSScreenNumber"];
    if (screenNumber == nil)
    {
        return std::nullopt;
    }

    auto const displayId = static_cast<CGDirectDisplayID>([screenNumber unsignedIntValue]);
    CGRect const bounds = ::CGDisplayBounds(displayId);
    bool const isPrimary = ::CGDisplayIsMain(displayId) != 0;
    return Monitor{detail::formatDisplayName(displayId),
                   static_cast<Monitor::PixelDiff>(bounds.origin.x),
                   static_cast<Monitor::PixelDiff>(bounds.origin.y),
                   static_cast<Monitor::Pixels>(bounds.size.width),
                   static_cast<Monitor::Pixels>(bounds.size.height),
                   isPrimary};
}

[[nodiscard]] auto refreshRateFromScreen(NSScreen* const screen) -> std::uint16_t
{
    if (screen == nil)
    {
        return 0u;
    }

    if (@available(macOS 12.0, *))
    {
        NSInteger const maxFps = [screen maximumFramesPerSecond];
        if (maxFps > 0)
        {
            return clampToUint16(static_cast<CGFloat>(maxFps));
        }
    }

    NSNumber* const screenNumber = screen.deviceDescription[@"NSScreenNumber"];
    if (screenNumber == nil)
    {
        return 0u;
    }

    auto const displayId = static_cast<CGDirectDisplayID>([screenNumber unsignedIntValue]);
    double rate = 0.0;
    if (CGDisplayModeRef const mode = ::CGDisplayCopyDisplayMode(displayId); mode != nullptr)
    {
        rate = ::CGDisplayModeGetRefreshRate(mode);
        ::CGDisplayModeRelease(mode);
    }

    if (rate <= 0.0)
    {
        rate = detail::SystemCoreGraphicsApi::displayRefreshRate(displayId);
    }

    auto const roundedRate = clampToUint16(static_cast<CGFloat>(rate));
    return roundedRate == 0u ? static_cast<std::uint16_t>(60u) : roundedRate;
}

[[nodiscard]] auto hostWindowFromHandle(RenderWindow::WindowHandle const handle) noexcept -> NSWindow*
{
    if (handle == nullptr)
    {
        return nil;
    }

    id const nsHandle = static_cast<id>(handle);
    if ([nsHandle isKindOfClass:[NSWindow class]])
    {
        return static_cast<NSWindow*>(nsHandle);
    }
    if ([nsHandle isKindOfClass:[NSView class]])
    {
        return [static_cast<NSView*>(nsHandle) window];
    }
    return nil;
}

[[nodiscard]] auto viewFromHandle(RenderWindow::WindowHandle const handle) noexcept -> NSView*
{
    if (handle == nullptr)
    {
        return nil;
    }

    id const nsHandle = static_cast<id>(handle);
    if ([nsHandle isKindOfClass:[NSWindow class]])
    {
        return [static_cast<NSWindow*>(nsHandle) contentView];
    }
    if ([nsHandle isKindOfClass:[NSView class]])
    {
        return static_cast<NSView*>(nsHandle);
    }
    return nil;
}

[[nodiscard]] auto backingScaleFactorForHandle(RenderWindow::WindowHandle const handle) noexcept -> double
{
    if (NSWindow* const window = hostWindowFromHandle(handle); window != nil)
    {
        if (CGFloat const scale = [window backingScaleFactor]; scale > 0.0)
        {
            return static_cast<double>(scale);
        }
        if (NSScreen* const screen = [window screen]; screen != nil)
        {
            if (CGFloat const screenScale = [screen backingScaleFactor]; screenScale > 0.0)
            {
                return static_cast<double>(screenScale);
            }
        }
    }

    if (NSScreen* const mainScreen = [NSScreen mainScreen]; mainScreen != nil)
    {
        if (CGFloat const scale = [mainScreen backingScaleFactor]; scale > 0.0)
        {
            return static_cast<double>(scale);
        }
    }

    return 1.0;
}

void syncMetalLayer(NSView* const view, CAMetalLayer* const layer, double const scale) noexcept
{
    if (view == nil || layer == nil)
    {
        return;
    }

    double const effectiveScale = scale > 0.0 ? scale : 1.0;
    [layer setContentsScale:static_cast<CGFloat>(effectiveScale)];

    NSRect const bounds = [view bounds];
    CGFloat const drawableWidth = std::max<CGFloat>(0.0, std::round(bounds.size.width * static_cast<CGFloat>(effectiveScale)));
    CGFloat const drawableHeight = std::max<CGFloat>(0.0, std::round(bounds.size.height * static_cast<CGFloat>(effectiveScale)));
    [layer setDrawableSize:CGSizeMake(drawableWidth, drawableHeight)];
}

} // namespace

auto resolveViewHandle(RenderWindow::WindowHandle const handle) -> conf::exp::expected<RenderWindow::ViewHandle, std::string>
{
    if (handle == nullptr)
    {
        return conf::exp::unexpected(std::string{"Cocoa window handle is null"});
    }

    @autoreleasepool
    {
        id const nsHandle = static_cast<id>(handle);
        if ([nsHandle isKindOfClass:[NSWindow class]])
        {
            NSView* const contentView = [static_cast<NSWindow*>(nsHandle) contentView];
            if (contentView == nil)
            {
                return conf::exp::unexpected(std::string{"Cocoa window has no content view"});
            }
            return static_cast<RenderWindow::ViewHandle>(contentView);
        }
        if ([nsHandle isKindOfClass:[NSView class]])
        {
            return static_cast<RenderWindow::ViewHandle>(nsHandle);
        }
        return conf::exp::unexpected(std::string{"Cocoa window handle must be an NSWindow or NSView"});
    }
}

RenderWindow::RenderWindow(Config const& config, WindowHandle const handle, bool const ownsHandle, std::optional<Monitor> monitor,
                           std::uint16_t const refreshRate) noexcept
    : gfx::RenderWindow(config)
    , mHandle(handle)
    , mOwnsHandle(ownsHandle)
{
    if (monitor.has_value())
    {
        mMonitor = std::move(monitor);
    }
    mRefreshRate = refreshRate;
}

auto RenderWindow::create(Config const& config) -> Expected
{
    @autoreleasepool
    {
        if ([NSThread currentThread] != [NSThread mainThread])
        {
            // See https://lists.apple.com/archives/cocoa-dev/2011/Feb/msg00460.html
            return conf::exp::unexpected(std::string{"Cannot create a window from a worker thread. (OS X limitation)"});
        }

        [NSApplication sharedApplication];

        NSScreen* const targetScreen = findTargetScreen(config.monitor);
        if (config.monitor.has_value() && targetScreen == nil)
        {
            return conf::exp::unexpected("Requested monitor '" + config.monitor->name() + "' was not found");
        }

        auto resolvedMonitor = monitorFromScreen(targetScreen);
        std::uint16_t const refreshRate = refreshRateFromScreen(targetScreen);

        NSRect const rawScreenFrame = targetScreen != nil ? [targetScreen frame] : NSZeroRect;
        detail::DisplayRect const screenFrame{
            static_cast<double>(rawScreenFrame.origin.x),
            static_cast<double>(rawScreenFrame.origin.y),
            static_cast<double>(rawScreenFrame.size.width),
            static_cast<double>(rawScreenFrame.size.height),
        };
        detail::DisplayRect const contentRect = detail::calculateCocoaContentRect(config, screenFrame);
        NSRect const frame = NSMakeRect(contentRect.x, contentRect.y, contentRect.width, contentRect.height);
        NSUInteger const styleMask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable;

        NSWindow* const nsWindow = [[NSWindow alloc] initWithContentRect:frame styleMask:styleMask backing:NSBackingStoreBuffered defer:NO screen:targetScreen];
        if (nsWindow == nil)
        {
            return conf::exp::unexpected(std::string{"Failed to allocate Cocoa NSWindow"});
        }

        [nsWindow setReleasedWhenClosed:NO];
        NSString* const title = [NSString stringWithUTF8String:config.windowName.c_str()];
        if (title != nil)
        {
            [nsWindow setTitle:title];
        }
        [nsWindow setBackgroundColor:[NSColor blackColor]];

        if (config.fullScreen && config.visible)
        {
            [nsWindow toggleFullScreen:nil];
        }

        if (config.visible)
        {
            [nsWindow makeKeyAndOrderFront:nil];
        }

        Config resolvedConfig = config;
        resolvedConfig.width = clampToUint16(static_cast<CGFloat>(contentRect.width));
        resolvedConfig.height = clampToUint16(static_cast<CGFloat>(contentRect.height));

        return Expected(RenderWindow(resolvedConfig, static_cast<WindowHandle>(nsWindow), true, std::move(resolvedMonitor), refreshRate));
    }
}

auto RenderWindow::attach(WindowHandle const window, Config const& config) -> Expected
{
    auto viewResult = resolveViewHandle(window);
    if (!viewResult)
    {
        return conf::exp::unexpected("Failed to wrap Cocoa window handle: " + std::move(viewResult).error());
    }

    @autoreleasepool
    {
        auto* const nsView = static_cast<NSView*>(viewResult.value());
        Config resolvedConfig = config;

        NSRect const bounds = [nsView bounds];
        if (bounds.size.width > 0.0 && bounds.size.height > 0.0)
        {
            resolvedConfig.width = clampToUint16(bounds.size.width);
            resolvedConfig.height = clampToUint16(bounds.size.height);
        }

        NSWindow* const hostWindow = hostWindowFromHandle(window);
        if (hostWindow != nil)
        {
            NSString* const title = [hostWindow title];
            if (title != nil && [title length] > 0)
            {
                resolvedConfig.windowName = [title UTF8String];
            }
        }

        NSScreen* screen = hostWindow != nil ? [hostWindow screen] : nil;
        if (screen == nil)
        {
            screen = findTargetScreen(std::nullopt);
        }

        auto resolvedMonitor = monitorFromScreen(screen);
        std::uint16_t const refreshRate = refreshRateFromScreen(screen);
        return Expected(RenderWindow(resolvedConfig, window, false, std::move(resolvedMonitor), refreshRate));
    }
}

// LCOV_EXCL_START
void RenderWindow::runEventLoop()
{
    @autoreleasepool
    {
        if ([NSThread currentThread] != [NSThread mainThread])
        {
            return;
        }

        [NSApplication sharedApplication];

        ApplicationDelegate* createdDelegate = nil;
        if ([NSApp delegate] == nil)
        {
            createdDelegate = [[ApplicationDelegate alloc] init];
            [NSApp setDelegate:createdDelegate];
        }

        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp activateIgnoringOtherApps:YES];
        [NSApp finishLaunching];
        [NSApp run];

        if (createdDelegate != nil)
        {
            [NSApp setDelegate:nil];
            [createdDelegate release];
        }
    }
}
// LCOV_EXCL_STOP

RenderWindow::RenderWindow(RenderWindow&& rhs) noexcept
    : gfx::RenderWindow(std::move(rhs))
    , mHandle(std::exchange(rhs.mHandle, nullptr))
    , mOwnsHandle(std::exchange(rhs.mOwnsHandle, false))
{}

RenderWindow& RenderWindow::operator=(RenderWindow&& rhs) noexcept
{
    if (this != &rhs)
    {
        releaseHandle();
        gfx::RenderWindow::operator=(std::move(rhs));
        mHandle = std::exchange(rhs.mHandle, nullptr);
        mOwnsHandle = std::exchange(rhs.mOwnsHandle, false);
    }
    return *this;
}

RenderWindow::~RenderWindow()
{
    releaseHandle();
}

void RenderWindow::releaseHandle() noexcept
{
    if (mOwnsHandle && mHandle != nullptr)
    {
        @autoreleasepool
        {
            auto* const nsWindow = static_cast<NSWindow*>(mHandle);
            [nsWindow close];
            [nsWindow release];
        }
    }
    mHandle = nullptr;
    mOwnsHandle = false;
}

bool RenderWindow::visible() const noexcept
{
    if (mHandle == nullptr)
    {
        return false;
    }

    @autoreleasepool
    {
        id const nsHandle = static_cast<id>(mHandle);
        if ([nsHandle isKindOfClass:[NSWindow class]])
        {
            return [static_cast<NSWindow*>(nsHandle) isVisible] == YES;
        }
        if ([nsHandle isKindOfClass:[NSView class]])
        {
            auto* const nsView = static_cast<NSView*>(nsHandle);
            NSWindow* const hostWindow = [nsView window];
            return ![nsView isHidden] && (hostWindow == nil || [hostWindow isVisible]);
        }
        return false;
    }
}

bool RenderWindow::hasFocus() const
{
    if (mHandle == nullptr)
    {
        return false;
    }

    @autoreleasepool
    {
        NSWindow* const window = hostWindowFromHandle(mHandle);
        if (window == nil)
        {
            return false;
        }

        return [window isKeyWindow] || [window isMainWindow];
    }
}

auto RenderWindow::backingScaleFactor() const noexcept -> double
{
    @autoreleasepool
    {
        return backingScaleFactorForHandle(mHandle);
    }
}

auto RenderWindow::drawableWidth() const noexcept -> std::uint32_t
{
    if (mHandle == nullptr)
    {
        return 0u;
    }
    return clampToUint32(static_cast<double>(width()) * backingScaleFactor());
}

auto RenderWindow::drawableHeight() const noexcept -> std::uint32_t
{
    if (mHandle == nullptr)
    {
        return 0u;
    }
    return clampToUint32(static_cast<double>(height()) * backingScaleFactor());
}

void RenderWindow::show()
{
    if (mHandle == nullptr)
    {
        return;
    }

    @autoreleasepool
    {
        id const nsHandle = static_cast<id>(mHandle);
        if ([nsHandle isKindOfClass:[NSWindow class]])
        {
            [static_cast<NSWindow*>(nsHandle) makeKeyAndOrderFront:nil];
        }
        else if ([nsHandle isKindOfClass:[NSView class]])
        {
            auto* const nsView = static_cast<NSView*>(nsHandle);
            [nsView setHidden:NO];
            if (NSWindow* const hostWindow = [nsView window]; hostWindow != nil)
            {
                [hostWindow makeKeyAndOrderFront:nil];
            }
        }
    }
}

void RenderWindow::resize()
{
    if (mHandle == nullptr)
    {
        return;
    }

    @autoreleasepool
    {
        NSView* const view = viewFromHandle(mHandle);
        id const nsHandle = static_cast<id>(mHandle);
        if ([nsHandle isKindOfClass:[NSWindow class]])
        {
            auto* const nsWindow = static_cast<NSWindow*>(nsHandle);
            NSRect const bounds = view != nil ? [view bounds] : [nsWindow contentRectForFrameRect:[nsWindow frame]];
            mWidth = clampToUint16(bounds.size.width);
            mHeight = clampToUint16(bounds.size.height);

            NSScreen* const screen = [nsWindow screen];
            if (screen != nil)
            {
                NSRect const screenFrame = [screen frame];
                NSRect const winFrame = [nsWindow frame];
                mStartX = clampToUint16(winFrame.origin.x - screenFrame.origin.x);
                CGFloat const topY = (screenFrame.origin.y + screenFrame.size.height) - (winFrame.origin.y + winFrame.size.height);
                mStartY = clampToUint16(topY);
                if (auto resolvedMonitor = monitorFromScreen(screen))
                {
                    mMonitor = std::move(resolvedMonitor);
                }
                mRefreshRate = refreshRateFromScreen(screen);
            }
        }
        else if (view != nil)
        {
            NSRect const bounds = [view bounds];
            mWidth = clampToUint16(bounds.size.width);
            mHeight = clampToUint16(bounds.size.height);
        }

        if (view != nil)
        {
            CALayer* const layer = [view layer];
            if (layer != nil && [layer isKindOfClass:[CAMetalLayer class]])
            {
                syncMetalLayer(view, static_cast<CAMetalLayer*>(layer), backingScaleFactorForHandle(mHandle));
            }
        }
    }
}

auto RenderWindow::getViewHandle() const noexcept -> ViewHandle
{
    @autoreleasepool
    {
        return static_cast<ViewHandle>(viewFromHandle(mHandle));
    }
}

auto RenderWindow::ensureMetalLayer() -> conf::exp::expected<MetalLayerHandle, std::string>
{
    auto viewResult = resolveViewHandle(mHandle);
    if (!viewResult)
    {
        return conf::exp::unexpected("Failed to configure CAMetalLayer: " + std::move(viewResult).error());
    }

    @autoreleasepool
    {
        auto* const view = static_cast<NSView*>(viewResult.value());
        CALayer* const existingLayer = [view layer];
        CAMetalLayer* metalLayer = nil;
        if (existingLayer != nil && [existingLayer isKindOfClass:[CAMetalLayer class]])
        {
            metalLayer = static_cast<CAMetalLayer*>(existingLayer);
        }
        else
        {
            metalLayer = [CAMetalLayer layer];
            if (metalLayer == nil)
            {
                return conf::exp::unexpected(std::string{"Failed to allocate QuartzCore CAMetalLayer"});
            }
            [view setLayer:metalLayer];
        }

        [view setWantsLayer:YES];
        syncMetalLayer(view, metalLayer, backingScaleFactorForHandle(mHandle));
        return static_cast<MetalLayerHandle>(metalLayer);
    }
}

auto RenderWindow::getMetalLayer() const noexcept -> MetalLayerHandle
{
    if (mHandle == nullptr)
    {
        return nullptr;
    }

    @autoreleasepool
    {
        NSView* const view = viewFromHandle(mHandle);
        if (view == nil)
        {
            return nullptr;
        }
        CALayer* const layer = [view layer];
        if (layer != nil && [layer isKindOfClass:[CAMetalLayer class]])
        {
            return static_cast<MetalLayerHandle>(layer);
        }
        return nullptr;
    }
}

} // namespace morpheus::gfx::macos
