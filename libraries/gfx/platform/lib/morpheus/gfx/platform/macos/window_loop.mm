#include <morpheus/core/conformance/ranges.hpp>
#include <morpheus/gfx/platform/macos/application_delegate.h>
#include <morpheus/gfx/platform/window_loop.hpp>

#include <boost/scope/scope_exit.hpp>

#import <Cocoa/Cocoa.h>

#include <atomic>
#include <cstdint>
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

struct WindowLoop::Impl {
    struct Entry {
        std::uint64_t entryId = 0u;
        std::uintptr_t nativeHandle = 0u;
        void const* windowId = nullptr;
        NSWindow* hostWindow = nil;
        std::shared_ptr<ResizeCallback> onResize;
        std::shared_ptr<CloseCallback> onClose;
        std::shared_ptr<UpdateCallback> onUpdate;
        id closeObserver = nil;
        id resizeObserver = nil;
        bool closed = false;
    };

    Impl() = default;
    ~Impl()
    {
        clearEntries();
    }

    Impl(Impl const&) = delete;
    auto operator=(Impl const&) -> Impl& = delete;

    Impl(Impl&& rhs) noexcept
        : entries(std::move(rhs.entries))
        , nextId(rhs.nextId)
        , running(rhs.running.load(std::memory_order_acquire))
        , stopRequested(rhs.stopRequested.load(std::memory_order_acquire))
    {}

    auto operator=(Impl&& rhs) noexcept -> Impl&
    {
        if (this != &rhs)
        {
            clearEntries();
            entries = std::move(rhs.entries);
            nextId = rhs.nextId;
            running.store(rhs.running.load(std::memory_order_acquire), std::memory_order_release);
            stopRequested.store(rhs.stopRequested.load(std::memory_order_acquire), std::memory_order_release);
        }
        return *this;
    }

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
        std::vector<std::shared_ptr<CloseCallback>> closeCallbacks;
        @autoreleasepool
        {
            std::erase_if(entries, [this, &closeCallbacks](Entry& entry) {
                if (!entry.closed)
                {
                    return false;
                }
                removeObservers(entry);
                if (entry.onClose)
                {
                    closeCallbacks.push_back(std::move(entry.onClose));
                }
                return true;
            });
            for (auto const& callback : closeCallbacks)
            {
                (*callback)();
            }
        }
    }

    [[nodiscard]] auto hasUpdateCallbacks() const noexcept -> bool
    {
        return conf::ranges::any_of(entries, [](Entry const& entry) { return static_cast<bool>(entry.onUpdate); });
    }

    void invokeUpdates()
    {
        std::vector<std::uint64_t> ids;
        ids.reserve(entries.size());
        for (auto const& entry : entries)
        {
            if (!entry.closed && entry.onUpdate)
            {
                ids.push_back(entry.entryId);
            }
        }

        for (std::uint64_t const targetId : ids)
        {
            if (stopRequested.load(std::memory_order_acquire))
            {
                break;
            }
            auto const it = conf::ranges::find_if(entries, [targetId](Entry const& entry) { return entry.entryId == targetId; });
            if (it != entries.end() && !it->closed && it->onUpdate)
            {
                auto callback = it->onUpdate;
                (*callback)();
            }
        }
    }

    std::vector<Entry> entries;
    std::uint64_t nextId = 0u;
    std::atomic<bool> running{false};
    std::atomic<bool> stopRequested{false};
};

WindowLoop::WindowLoop() = default;

WindowLoop::~WindowLoop() = default;

WindowLoop::WindowLoop(WindowLoop&&) noexcept = default;
auto WindowLoop::operator=(WindowLoop&&) noexcept -> WindowLoop& = default;

auto WindowLoop::addWindowImpl(std::uintptr_t const nativeHandle, void* const /*nativeDisplay*/, void const* const windowId, ResizeCallback onResize,
                               CloseCallback onClose, CloseCallback /*onDestroy*/, UpdateCallback onUpdate) -> bool
{
    if (nativeHandle == 0u)
    {
        return false;
    }

    auto const duplicate =
        conf::ranges::any_of(mImpl->entries, [nativeHandle](Impl::Entry const& entry) { return !entry.closed && entry.nativeHandle == nativeHandle; });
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

        // Reserve before registering NotificationCenter observers so push_back cannot throw afterwards.
        mImpl->entries.reserve(mImpl->entries.size() + 1u);

        Impl::Entry entry;
        entry.entryId = ++mImpl->nextId;
        entry.nativeHandle = nativeHandle;
        entry.windowId = windowId;
        entry.hostWindow = hostWindow;
        entry.onResize = onResize ? std::make_shared<ResizeCallback>(std::move(onResize)) : nullptr;
        entry.onClose = onClose ? std::make_shared<CloseCallback>(std::move(onClose)) : nullptr;
        entry.onUpdate = onUpdate ? std::make_shared<UpdateCallback>(std::move(onUpdate)) : nullptr;

        Impl* const impl = std::addressof(*mImpl);
        NSNotificationCenter* const center = [NSNotificationCenter defaultCenter];

        entry.closeObserver = [center addObserverForName:NSWindowWillCloseNotification
                                                  object:hostWindow
                                                   queue:nil
                                              usingBlock:^(NSNotification* /*note*/) {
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
                                               usingBlock:^(NSNotification* /*note*/) {
                                                   std::shared_ptr<ResizeCallback> resizeCallback;
                                                   for (auto& candidate : impl->entries)
                                                   {
                                                       if (candidate.nativeHandle == nativeHandle && !candidate.closed && candidate.onResize)
                                                       {
                                                           resizeCallback = candidate.onResize;
                                                           break;
                                                       }
                                                   }
                                                   if (resizeCallback)
                                                   {
                                                       (*resizeCallback)();
                                                   }
                                               }];

        mImpl->entries.push_back(std::move(entry));
        return true;
    }
}

auto WindowLoop::removeWindowImpl(std::uintptr_t const nativeHandle, void* const /*nativeDisplay*/, void const* const windowId) noexcept -> bool
{
    @autoreleasepool
    {
        auto const it = conf::ranges::find_if(mImpl->entries, [nativeHandle, windowId](Impl::Entry const& entry) {
            if (nativeHandle != 0u)
            {
                return entry.nativeHandle == nativeHandle;
            }
            return windowId != nullptr && entry.windowId == windowId;
        });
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
    mImpl->clearEntries();
}

auto WindowLoop::windowCount() const noexcept -> std::size_t
{
    return static_cast<std::size_t>(conf::ranges::count_if(mImpl->entries, [](Impl::Entry const& entry) { return !entry.closed; }));
}

// LCOV_EXCL_START
auto WindowLoop::pollEvents() -> bool
{
    if (mImpl->entries.empty())
    {
        return false;
    }

    mImpl->stopRequested.store(false, std::memory_order_release);

    @autoreleasepool
    {
        if ([NSThread currentThread] != [NSThread mainThread])
        {
            return false;
        }

        [NSApplication sharedApplication];

        while (NSEvent* const event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate distantPast] inMode:NSDefaultRunLoopMode dequeue:YES])
        {
            [NSApp sendEvent:event];
        }
        [NSApp updateWindows];

        mImpl->pruneClosed();
        if (mImpl->entries.empty() || mImpl->stopRequested.load(std::memory_order_acquire))
        {
            return false;
        }

        mImpl->invokeUpdates();
        mImpl->pruneClosed();
    }

    return !mImpl->stopRequested.load(std::memory_order_acquire) && !mImpl->entries.empty();
}

void WindowLoop::run()
{
    if (mImpl->entries.empty())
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

        mImpl->stopRequested.store(false, std::memory_order_release);
        mImpl->running.store(true, std::memory_order_release);
        auto const runningGuard = boost::scope::make_scope_exit([this]() noexcept { mImpl->running.store(false, std::memory_order_release); });

        while (!mImpl->stopRequested.load(std::memory_order_acquire) && !mImpl->entries.empty())
        {
            @autoreleasepool
            {
                NSDate* const waitDate = mImpl->hasUpdateCallbacks() ? [NSDate distantPast] : [NSDate distantFuture];
                if (NSEvent* const firstEvent = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:waitDate inMode:NSDefaultRunLoopMode dequeue:YES])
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

                mImpl->pruneClosed();
                if (mImpl->stopRequested.load(std::memory_order_acquire) || mImpl->entries.empty())
                {
                    break;
                }

                mImpl->invokeUpdates();
                mImpl->pruneClosed();
            }
        }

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
    mImpl->stopRequested.store(true, std::memory_order_release);
    if (mImpl->running.load(std::memory_order_acquire))
    {
        @autoreleasepool
        {
            NSEvent* const wakeEvent = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                                          location:NSZeroPoint
                                                     modifierFlags:0
                                                         timestamp:0
                                                      windowNumber:0
                                                           context:nil
                                                           subtype:0
                                                             data1:0
                                                             data2:0];
            if (wakeEvent != nil)
            {
                [NSApp postEvent:wakeEvent atStart:NO];
            }
        }
    }
}

auto WindowLoop::isRunning() const noexcept -> bool
{
    return mImpl->running.load(std::memory_order_acquire);
}

} // namespace morpheus::gfx
