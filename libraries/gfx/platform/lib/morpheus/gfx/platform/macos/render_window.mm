
#include <morpheus/core/base/exceptions.hpp>
#include <morpheus/gfx/platform/macos/application_delegate.h>
#include <morpheus/gfx/platform/macos/detail/monitor.hpp>
#include <morpheus/gfx/platform/macos/render_window.hpp>
#include <morpheus/gfx/platform/macos/window_delegate.h>

#import "Cocoa/Cocoa.h"

namespace morpheus::gfx::macos
{

namespace
{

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

} // namespace

RenderWindow::RenderWindow(Config const& config)
    : gfx::RenderWindow(config)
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

        NSScreen* targetScreen = findTargetScreen(config.monitor);
        if (config.monitor.has_value() && targetScreen == nil)
        {
            throwRuntimeException("Requested monitor '" + config.monitor->name() + "' was not found");
        }

        if (auto resolvedMonitor = monitorFromScreen(targetScreen))
        {
            mMonitor = std::move(resolvedMonitor);
        }

        NSString* title = [[NSString alloc] initWithUTF8String:config.windowName.c_str()];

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

RenderWindow::RenderWindow(RenderWindow&& rhs) noexcept
    : gfx::RenderWindow(std::move(rhs))
    , mHandle(std::exchange(rhs.mHandle, nullptr))
{}

RenderWindow& RenderWindow::operator=(RenderWindow&& rhs) noexcept
{
    if (this != &rhs)
    {
        @autoreleasepool
        {
            if (mHandle)
            {
                [(NSWindow*)mHandle close];
                [(NSWindow*)mHandle release];
            }
        }
        gfx::RenderWindow::operator=(std::move(rhs));
        mHandle = std::exchange(rhs.mHandle, nullptr);
    }
    return *this;
}

RenderWindow::~RenderWindow()
{
    @autoreleasepool
    {
        if (mHandle)
        {
            [(NSWindow*)mHandle close];
            [(NSWindow*)mHandle release];
        }
    }
}

bool RenderWindow::hasFocus() const
{
    @autoreleasepool
    {
        NSWindow* window = (NSWindow*)mHandle;
        if (!window)
            return false;

        return [window isKeyWindow] || [window isMainWindow];
    }
}

void RenderWindow::show()
{
    [(NSWindow*)mHandle makeKeyAndOrderFront:nil];
}

} // namespace morpheus::gfx::macos
