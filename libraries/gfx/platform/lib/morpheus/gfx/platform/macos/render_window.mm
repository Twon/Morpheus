#include <morpheus/core/base/exceptions.hpp>
#include <morpheus/gfx/platform/macos/application_delegate.h>
#include <morpheus/gfx/platform/macos/detail/monitor.hpp>
#include <morpheus/gfx/platform/macos/render_window.hpp>
#include <morpheus/gfx/platform/macos/window_delegate.h>

#import "Cocoa/Cocoa.h"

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
    CGDisplayModeRef const mode = ::CGDisplayCopyDisplayMode(displayId);
    if (mode == nullptr)
    {
        return 0u;
    }

    double const rate = ::CGDisplayModeGetRefreshRate(mode);
    ::CGDisplayModeRelease(mode);
    auto const roundedRate = clampToUint16(static_cast<CGFloat>(rate));
    return roundedRate == 0u ? static_cast<std::uint16_t>(60u) : roundedRate;
}

} // namespace

RenderWindow::RenderWindow(Config const& config,
                           WindowHandle const handle,
                           bool const ownsHandle,
                           std::optional<Monitor> monitor,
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

        NSWindow* const nsWindow = [[NSWindow alloc] initWithContentRect:frame
                                                               styleMask:styleMask
                                                                 backing:NSBackingStoreBuffered
                                                                   defer:NO
                                                                  screen:targetScreen];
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

        return RenderWindow(resolvedConfig, static_cast<WindowHandle>(nsWindow), true, std::move(resolvedMonitor), refreshRate);
    }
}

auto RenderWindow::create(WindowHandle const window, Config const& config) -> Expected
{
    if (window == nullptr)
    {
        return conf::exp::unexpected(std::string{"Failed to wrap Cocoa window handle: handle is null"});
    }

    @autoreleasepool
    {
        id const nsHandle = static_cast<id>(window);
        Config resolvedConfig = config;
        NSScreen* screen = nil;

        if ([nsHandle isKindOfClass:[NSWindow class]])
        {
            auto* const nsWindow = static_cast<NSWindow*>(nsHandle);
            NSView* const contentView = [nsWindow contentView];
            NSRect const bounds = contentView != nil ? [contentView bounds] : [nsWindow contentRectForFrameRect:[nsWindow frame]];
            if (bounds.size.width > 0.0 && bounds.size.height > 0.0)
            {
                resolvedConfig.width = clampToUint16(bounds.size.width);
                resolvedConfig.height = clampToUint16(bounds.size.height);
            }
            NSString* const title = [nsWindow title];
            if (title != nil && [title length] > 0)
            {
                resolvedConfig.windowName = [title UTF8String];
            }
            screen = [nsWindow screen];
            if (screen == nil)
            {
                screen = findTargetScreen(std::nullopt);
            }
        }
        else if ([nsHandle isKindOfClass:[NSView class]])
        {
            auto* const nsView = static_cast<NSView*>(nsHandle);
            NSRect const bounds = [nsView bounds];
            if (bounds.size.width > 0.0 && bounds.size.height > 0.0)
            {
                resolvedConfig.width = clampToUint16(bounds.size.width);
                resolvedConfig.height = clampToUint16(bounds.size.height);
            }
            NSWindow* const hostWindow = [nsView window];
            screen = hostWindow != nil ? [hostWindow screen] : findTargetScreen(std::nullopt);
        }
        else
        {
            return conf::exp::unexpected(std::string{"Failed to wrap Cocoa window handle: handle must be an NSWindow or NSView"});
        }

        auto resolvedMonitor = monitorFromScreen(screen);
        std::uint16_t const refreshRate = refreshRateFromScreen(screen);
        return RenderWindow(resolvedConfig, window, false, std::move(resolvedMonitor), refreshRate);
    }
}

RenderWindow::RenderWindow(Config const& config)
    : gfx::RenderWindow(config)
    , mOwnsHandle(true)
{
    @autoreleasepool
    {

        if ([NSThread currentThread] != [NSThread mainThread])
        {
            // See
            // https://lists.apple.com/archives/cocoa-dev/2011/Feb/msg00460.html
            throwRuntimeException("Cannot create a window from a worker "
                                  "thread. (OS X limitation)");
        }

        [NSApplication sharedApplication];

        NSScreen* targetScreen = findTargetScreen(config.monitor);
        if (config.monitor.has_value() && targetScreen == nil)
        {
            throwRuntimeException("Requested monitor '" + config.monitor->name() + "' was not found");
        }

        if (auto resolvedMonitor = monitorFromScreen(targetScreen))
        {
            mMonitor = std::move(resolvedMonitor);
        }
        mRefreshRate = refreshRateFromScreen(targetScreen);

        NSString* title = [NSString stringWithUTF8String:config.windowName.c_str()];

        NSRect const rawScreenFrame = targetScreen != nil ? [targetScreen frame] : NSZeroRect;
        detail::DisplayRect const screenFrame{
            static_cast<double>(rawScreenFrame.origin.x),
            static_cast<double>(rawScreenFrame.origin.y),
            static_cast<double>(rawScreenFrame.size.width),
            static_cast<double>(rawScreenFrame.size.height),
        };
        detail::DisplayRect const contentRect = detail::calculateCocoaContentRect(config, screenFrame);
        NSRect const frame = NSMakeRect(contentRect.x, contentRect.y, contentRect.width, contentRect.height);
        NSUInteger styleMask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable;
        mHandle = [[NSWindow alloc] initWithContentRect:frame styleMask:styleMask backing:NSBackingStoreBuffered defer:NO screen:targetScreen];
        [(NSWindow*)mHandle setReleasedWhenClosed:NO];
        [(NSWindow*)mHandle setTitle:title];

        if (config.fullScreen)
        {
            [(NSWindow*)mHandle toggleFullScreen:nil];
        }

        if (config.visible)
        {
            [(NSWindow*)mHandle makeKeyAndOrderFront:nil];
        }

        [NSApp setDelegate:[ApplicationDelegate alloc]];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp activateIgnoringOtherApps:YES];

        [(NSWindow*)mHandle setBackgroundColor:[NSColor blackColor]];
        // [window setIsVisible:YES];
        // [window makeKeyAndOrderFront:windoAw];
        [[NSApplication sharedApplication] finishLaunching];
        [NSApp run];
        //[(NSWindow *)mHandle setDelegate: [WindowDelegate alloc]];
    }
}

RenderWindow::RenderWindow(WindowHandle const window)
    : mHandle(window)
    , mOwnsHandle(false)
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
            [(NSWindow*)window setDelegate:[WindowDelegate alloc]];
            // We have a window.
            // m_delegate = [[SFWindowController alloc] initWithWindow:nsHandle];
        }
        else if ([nsHandle isKindOfClass:[NSView class]])
        {
            // We have a window.
            // m_delegate = [[SFWindowController alloc] initWithWindow:nsHandle];
        }
    }
}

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
        id const nsHandle = static_cast<id>(mHandle);
        NSWindow* window = nil;
        if ([nsHandle isKindOfClass:[NSWindow class]])
        {
            window = static_cast<NSWindow*>(nsHandle);
        }
        else if ([nsHandle isKindOfClass:[NSView class]])
        {
            window = [static_cast<NSView*>(nsHandle) window];
        }
        if (window == nil)
        {
            return false;
        }

        return [window isKeyWindow] || [window isMainWindow];
    }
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
        id const nsHandle = static_cast<id>(mHandle);
        if ([nsHandle isKindOfClass:[NSWindow class]])
        {
            auto* const nsWindow = static_cast<NSWindow*>(nsHandle);
            NSView* const contentView = [nsWindow contentView];
            NSRect const bounds = contentView != nil ? [contentView bounds] : [nsWindow contentRectForFrameRect:[nsWindow frame]];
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
        else if ([nsHandle isKindOfClass:[NSView class]])
        {
            auto* const nsView = static_cast<NSView*>(nsHandle);
            NSRect const bounds = [nsView bounds];
            mWidth = clampToUint16(bounds.size.width);
            mHeight = clampToUint16(bounds.size.height);
        }
    }
}

} // namespace morpheus::gfx::macos
