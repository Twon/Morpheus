#include <morpheus/core/conformance/ranges.hpp>
#include <morpheus/gfx/platform/window_loop.hpp>

#include <boost/scope/scope_exit.hpp>

#include <X11/Xlib.h>
#include <poll.h>

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace morpheus::gfx
{

namespace
{

// LCOV_EXCL_START
[[nodiscard]] auto eventWindowHandle(::XEvent const& event) noexcept -> ::Window
{
    switch (event.type)
    {
    case DestroyNotify:
        return event.xdestroywindow.window;
    case ConfigureNotify:
        return event.xconfigure.window;
    case ClientMessage:
        return event.xclient.window;
    default:
        return event.xany.window; // LCOV_EXCL_LINE
    }
}

} // namespace

struct WindowLoop::Impl
{
    struct Entry
    {
        std::uint64_t id = 0u;
        std::uintptr_t nativeHandle = 0u;
        void const* windowId = nullptr;
        ::Display* display = nullptr;
        ::Window window{};
        ::Atom wmProtocols = None;
        ::Atom wmDeleteWindow = None;
        std::shared_ptr<ResizeCallback> onResize;
        std::shared_ptr<CloseCallback> onClose;
        std::shared_ptr<CloseCallback> onDestroy;
        std::shared_ptr<UpdateCallback> onUpdate;
        bool closed = false;
    };

    struct PredicateArg
    {
        ::Display* display = nullptr;
        std::vector<Entry> const* entries = nullptr;
    };

    static auto isEventForTrackedWindow(::Display* /*display*/, ::XEvent* const candidate, ::XPointer const arg) noexcept -> Bool
    {
        if (candidate == nullptr || arg == nullptr)
        {
            return False; // LCOV_EXCL_LINE
        }

        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        auto const* const predArg = reinterpret_cast<PredicateArg const*>(arg);
        ::Window const target = eventWindowHandle(*candidate);
        for (auto const& entry : *predArg->entries)
        {
            if (!entry.closed && entry.display == predArg->display && entry.window == target)
            {
                return True;
            }
        }
        return False;
    }

    void pumpEventsForDisplay(::Display* const display)
    {
        // Pull any events sitting in the X11 socket buffer into Xlib's local queue before
        // XCheckIfEvent scans it. XPending() flushes and reads when the local queue is empty;
        // if unrelated events remain queued (e.g. on a shared display), poll() + XSync(False)
        // drains newly arrived socket bytes without discarding queued events.
        (void)XPending(display);
        ::pollfd pfd{ConnectionNumber(display), POLLIN, 0};
        if (::poll(&pfd, 1, 0) > 0 && (pfd.revents & POLLIN) != 0)
        {
            XSync(display, False);
        }

        PredicateArg predArg{display, &entries};
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        auto* const argPtr = reinterpret_cast<::XPointer>(&predArg);

        ::XEvent event{};
        while (XCheckIfEvent(display, &event, &isEventForTrackedWindow, argPtr) != 0)
        {
            ::Window const target = eventWindowHandle(event);
            std::shared_ptr<ResizeCallback> resizeCallback;
            std::shared_ptr<CloseCallback> closeCallback;
            std::shared_ptr<CloseCallback> destroyCallback;
            for (auto& entry : entries)
            {
                if (entry.closed || entry.display != display || entry.window != target)
                {
                    continue;
                }

                if (event.type == DestroyNotify)
                {
                    entry.closed = true;
                    destroyCallback = entry.onDestroy;
                }
                else if (event.type == ClientMessage && entry.wmProtocols != None && entry.wmDeleteWindow != None &&
                         event.xclient.message_type == entry.wmProtocols && event.xclient.format == 32 &&
                         static_cast<::Atom>(event.xclient.data.l[0]) == entry.wmDeleteWindow)
                {
                    entry.closed = true;
                    closeCallback = entry.onClose;
                }
                else if (event.type == ConfigureNotify && entry.onResize)
                {
                    resizeCallback = entry.onResize;
                }
                break;
            }
            if (closeCallback)
            {
                (*closeCallback)();
            }
            else if (destroyCallback)
            {
                (*destroyCallback)();
            }
            else if (resizeCallback)
            {
                (*resizeCallback)();
            }
        }
    }

    void pumpAllDisplays()
    {
        std::vector<::Display*> visited;
        visited.reserve(entries.size());
        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            ::Display* const display = entries[i].display;
            if (entries[i].closed || display == nullptr)
            {
                continue; // LCOV_EXCL_LINE
            }
            if (conf::ranges::find(visited, display) != visited.end())
            {
                continue;
            }
            visited.push_back(display);
            pumpEventsForDisplay(display);
        }
    }

    void waitForAnyDisplayEvent()
    {
        std::vector<::pollfd> fds;
        fds.reserve(entries.size());
        for (auto const& entry : entries)
        {
            if (entry.closed || entry.display == nullptr)
            {
                continue;
            }
            XFlush(entry.display);
            int const fd = ConnectionNumber(entry.display);
            bool const alreadyAdded = conf::ranges::any_of(fds, [fd](::pollfd const& p) { return p.fd == fd; });
            if (!alreadyAdded)
            {
                fds.push_back(::pollfd{fd, POLLIN, 0});
            }
        }
        if (!fds.empty())
        {
            (void)::poll(fds.data(), static_cast<::nfds_t>(fds.size()), 50);
        }
    }

    void pruneClosed() noexcept
    {
        std::erase_if(entries, [](Entry const& entry) { return entry.closed; });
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
                ids.push_back(entry.id);
            }
        }

        for (std::uint64_t const id : ids)
        {
            if (stopRequested)
            {
                break;
            }
            auto const it = conf::ranges::find_if(entries, [id](Entry const& entry) { return entry.id == id; });
            if (it != entries.end() && !it->closed && it->onUpdate)
            {
                auto callback = it->onUpdate;
                (*callback)();
            }
        }
    }
    // LCOV_EXCL_STOP

    std::vector<Entry> entries;
    std::uint64_t nextId = 0u;
    bool running = false;
    bool stopRequested = false;
};

WindowLoop::WindowLoop() = default;

WindowLoop::~WindowLoop() = default;

WindowLoop::WindowLoop(WindowLoop&&) noexcept = default;
auto WindowLoop::operator=(WindowLoop&&) noexcept -> WindowLoop& = default;

auto WindowLoop::addWindowImpl(std::uintptr_t const nativeHandle,
                               void* const nativeDisplay,
                               void const* const windowId,
                               ResizeCallback onResize,
                               CloseCallback onClose,
                               CloseCallback onDestroy,
                               UpdateCallback onUpdate) -> bool
{
    if (nativeHandle == 0u || nativeDisplay == nullptr)
    {
        return false;
    }

    auto* const display = static_cast<::Display*>(nativeDisplay);
    auto const duplicate = conf::ranges::any_of(mImpl->entries,
                                                [nativeHandle, display](Impl::Entry const& entry)
                                                { return !entry.closed && entry.display == display && entry.nativeHandle == nativeHandle; });
    if (duplicate)
    {
        return false;
    }

    auto const window = static_cast<::Window>(nativeHandle);
    ::Atom const wmProtocols = XInternAtom(display, "WM_PROTOCOLS", False);
    ::Atom const wmDeleteWindow = XInternAtom(display, "WM_DELETE_WINDOW", False);

    mImpl->entries.push_back(Impl::Entry{++mImpl->nextId,
                                         nativeHandle,
                                         windowId,
                                         display,
                                         window,
                                         wmProtocols,
                                         wmDeleteWindow,
                                         onResize ? std::make_shared<ResizeCallback>(std::move(onResize)) : nullptr,
                                         onClose ? std::make_shared<CloseCallback>(std::move(onClose)) : nullptr,
                                         onDestroy ? std::make_shared<CloseCallback>(std::move(onDestroy)) : nullptr,
                                         onUpdate ? std::make_shared<UpdateCallback>(std::move(onUpdate)) : nullptr,
                                         false});
    return true;
}

auto WindowLoop::removeWindowImpl(std::uintptr_t const nativeHandle, void* const nativeDisplay, void const* const windowId) noexcept -> bool
{
    auto* const display = static_cast<::Display*>(nativeDisplay);
    auto const it = conf::ranges::find_if(mImpl->entries,
                                          [nativeHandle, display, windowId](Impl::Entry const& entry)
                                          {
                                              if (nativeHandle != 0u)
                                              {
                                                  return entry.nativeHandle == nativeHandle && (display == nullptr || entry.display == display);
                                              }
                                              return windowId != nullptr && entry.windowId == windowId;
                                          });
    if (it == mImpl->entries.end())
    {
        return false;
    }
    mImpl->entries.erase(it);
    return true;
}

void WindowLoop::clear() noexcept
{
    mImpl->entries.clear();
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

    mImpl->stopRequested = false;

    mImpl->pumpAllDisplays();
    mImpl->pruneClosed();
    if (!mImpl->stopRequested && !mImpl->entries.empty())
    {
        mImpl->invokeUpdates();
        mImpl->pruneClosed();
    }

    return !mImpl->stopRequested && !mImpl->entries.empty();
}

void WindowLoop::run()
{
    if (mImpl->entries.empty())
    {
        return;
    }

    mImpl->stopRequested = false;
    mImpl->running = true;
    auto const runningGuard = boost::scope::make_scope_exit([this]() noexcept { mImpl->running = false; });

    while (!mImpl->stopRequested && !mImpl->entries.empty())
    {
        mImpl->pumpAllDisplays();
        mImpl->pruneClosed();
        if (mImpl->stopRequested || mImpl->entries.empty())
        {
            break;
        }

        if (mImpl->hasUpdateCallbacks())
        {
            mImpl->invokeUpdates();
            mImpl->pruneClosed();
        }
        else
        {
            mImpl->waitForAnyDisplayEvent();
        }
    }
}
// LCOV_EXCL_STOP

void WindowLoop::stop() noexcept
{
    mImpl->stopRequested = true;
}

auto WindowLoop::isRunning() const noexcept -> bool
{
    return mImpl->running;
}

} // namespace morpheus::gfx
