#include <morpheus/gfx/platform/macos/application_delegate.h>
#include <morpheus/gfx/platform/window_loop.hpp>

#import <Cocoa/Cocoa.h>

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

namespace morpheus::gfx
{

namespace
{

[[nodiscard]] auto hostWindowFromHandle(std::uintptr_t const nativeHandle) noexcept -> NSWindow*
{
    if (nativeHandle == 0u)
    {
        return nil;
    }

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    id const nsHandle = reinterpret_cast<id>(nativeHandle);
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

} // namespace

struct WindowLoop::Impl
{
    struct Entry
    {
        std::uintptr_t nativeHandle = 0u;
        NSWindow* hostWindow = nil;
        ResizeCallback onResize;
        UpdateCallback onUpdate;
        id closeObserver = nil;
        id resizeObserver = nil;
        bool closed = false;
    };

    ~Impl() { clearEntries(); }

    void removeObservers(Entry& entry) noexcept
    {
        NSNotificationCenter* const center = [NSNotificationCenter defaultCenter];
        if (entry.closeObserver != nil)
        {
            [center removeObserver:entry.closeObserver];
            entry.closeObserver = nil;
        }
        if (entry.resizeObserver != nil)
        {
            [center removeObserver:entry.resizeObserver];
            entry.resizeObserver = nil;
        }
    }

    void clearEntries() noexcept
    {
        @autoreleasepool
        {
            for (auto& entry : entries)
            {
                removeObservers(entry);
            }
            entries.clear();
        }
    }

    void pruneClosed() noexcept
    {
        @autoreleasepool
        {
            auto const it = std::remove_if(entries.begin(),
                                           entries.end(),
                                           [this](Entry& entry)
                                           {
                                               if (!entry.closed)
                                               {
                                                   return false;
                                               }
                                               removeObservers(entry);
                                               return true;
                                           });
            entries.erase(it, entries.end());
        }
    }

    [[nodiscard]] auto hasUpdateCallbacks() const noexcept -> bool
    {
        return std::any_of(entries.begin(), entries.end(), [](Entry const& entry) { return static_cast<bool>(entry.onUpdate); });
    }

    void invokeUpdates()
    {
        // Iterate by index because an update callback may add/remove windows or call stop().
        for (std::size_t i = 0; i < entries.size() && running; ++i)
        {
            if (!entries[i].closed && entries[i].onUpdate)
            {
                entries[i].onUpdate();
            }
        }
    }

    std::vector<Entry> entries;
    bool running = false;
};

WindowLoop::WindowLoop()
    : mImpl(std::make_unique<Impl>())
{}

WindowLoop::~WindowLoop() = default;

WindowLoop::WindowLoop(WindowLoop&&) noexcept = default;
auto WindowLoop::operator=(WindowLoop&&) noexcept -> WindowLoop& = default;

auto WindowLoop::addWindowImpl(std::uintptr_t const nativeHandle,
                               void* const /*nativeDisplay*/,
                               ResizeCallback onResize,
                               UpdateCallback onUpdate) -> bool
{
    if (nativeHandle == 0u || !mImpl)
    {
        return false;
    }

    auto const duplicate = std::any_of(mImpl->entries.begin(),
                                       mImpl->entries.end(),
                                       [nativeHandle](Impl::Entry const& entry) { return !entry.closed && entry.nativeHandle == nativeHandle; });
    if (duplicate)
    {
        return false;
    }

    @autoreleasepool
    {
        NSWindow* const hostWindow = hostWindowFromHandle(nativeHandle);
        if (hostWindow == nil)
        {
            return false;
        }

        Impl::Entry entry;
        entry.nativeHandle = nativeHandle;
        entry.hostWindow = hostWindow;
        entry.onResize = std::move(onResize);
        entry.onUpdate = std::move(onUpdate);

        Impl* const impl = mImpl.get();
        NSNotificationCenter* const center = [NSNotificationCenter defaultCenter];

        entry.closeObserver = [center addObserverForName:NSWindowWillCloseNotification
                                                  object:hostWindow
                                                   queue:nil
                                              usingBlock:^(NSNotification* /*note*/)
                                              {
                                                  for (auto& candidate : impl->entries)
                                                  {
                                                      if (candidate.nativeHandle == nativeHandle)
                                                      {
                                                          candidate.closed = true;
                                                          break;
                                                      }
                                                  }
                                              }];

        entry.resizeObserver = [center addObserverForName:NSWindowDidResizeNotification
                                                   object:hostWindow
                                                    queue:nil
                                               usingBlock:^(NSNotification* /*note*/)
                                               {
                                                   for (auto& candidate : impl->entries)
                                                   {
                                                       if (candidate.nativeHandle == nativeHandle && !candidate.closed && candidate.onResize)
                                                       {
                                                           candidate.onResize();
                                                           break;
                                                       }
                                                   }
                                               }];

        mImpl->entries.push_back(std::move(entry));
        return true;
    }
}

auto WindowLoop::removeWindowImpl(std::uintptr_t const nativeHandle) noexcept -> bool
{
    if (nativeHandle == 0u || !mImpl)
    {
        return false;
    }

    @autoreleasepool
    {
        auto const it = std::find_if(mImpl->entries.begin(),
                                     mImpl->entries.end(),
                                     [nativeHandle](Impl::Entry const& entry) { return entry.nativeHandle == nativeHandle; });
        if (it == mImpl->entries.end())
        {
            return false;
        }
        mImpl->removeObservers(*it);
        mImpl->entries.erase(it);
        return true;
    }
}

void WindowLoop::clear() noexcept
{
    if (mImpl)
    {
        mImpl->clearEntries();
    }
}

auto WindowLoop::windowCount() const noexcept -> std::size_t
{
    if (!mImpl)
    {
        return 0u;
    }
    return static_cast<std::size_t>(
        std::count_if(mImpl->entries.begin(), mImpl->entries.end(), [](Impl::Entry const& entry) { return !entry.closed; }));
}

// LCOV_EXCL_START
auto WindowLoop::pollEvents() -> bool
{
    if (!mImpl || mImpl->entries.empty())
    {
        return false;
    }

    @autoreleasepool
    {
        if ([NSThread currentThread] != [NSThread mainThread])
        {
            return false;
        }

        [NSApplication sharedApplication];

        while (NSEvent* const event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                         untilDate:[NSDate distantPast]
                                                            inMode:NSDefaultRunLoopMode
                                                           dequeue:YES])
        {
            [NSApp sendEvent:event];
        }
        [NSApp updateWindows];
    }

    mImpl->pruneClosed();
    if (mImpl->entries.empty())
    {
        return false;
    }

    bool const wasRunning = mImpl->running;
    mImpl->running = true;
    mImpl->invokeUpdates();
    mImpl->pruneClosed();

    bool const keepGoing = mImpl->running && !mImpl->entries.empty();
    if (!wasRunning)
    {
        mImpl->running = false;
    }
    return keepGoing;
}

void WindowLoop::run()
{
    if (!mImpl || mImpl->entries.empty())
    {
        return;
    }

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
        if (![[NSRunningApplication currentApplication] isFinishedLaunching])
        {
            [NSApp finishLaunching];
        }

        mImpl->running = true;
        while (mImpl->running && !mImpl->entries.empty())
        {
            @autoreleasepool
            {
                NSDate* const waitDate = mImpl->hasUpdateCallbacks() ? [NSDate distantPast] : [NSDate distantFuture];
                if (NSEvent* const firstEvent = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                                   untilDate:waitDate
                                                                      inMode:NSDefaultRunLoopMode
                                                                     dequeue:YES])
                {
                    [NSApp sendEvent:firstEvent];
                    while (NSEvent* const nextEvent = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                                          untilDate:[NSDate distantPast]
                                                                             inMode:NSDefaultRunLoopMode
                                                                            dequeue:YES])
                    {
                        [NSApp sendEvent:nextEvent];
                    }
                }
                [NSApp updateWindows];
            }

            mImpl->pruneClosed();
            if (!mImpl->running || mImpl->entries.empty())
            {
                break;
            }

            mImpl->invokeUpdates();
            mImpl->pruneClosed();
        }
        mImpl->running = false;

        if (createdDelegate != nil)
        {
            [NSApp setDelegate:nil];
            [createdDelegate release];
        }
    }
}
// LCOV_EXCL_STOP

void WindowLoop::stop() noexcept
{
    if (mImpl)
    {
        mImpl->running = false;
    }
}

auto WindowLoop::isRunning() const noexcept -> bool
{
    return mImpl && mImpl->running;
}

} // namespace morpheus::gfx
