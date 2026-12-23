#include <morpheus/core/base/prerequisites.hpp>
#include <morpheus/core/conformance/ranges.hpp>
#include <morpheus/gfx/platform/window_loop.hpp>

#include <boost/scope/scope_exit.hpp>

#include <atomic>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace morpheus::gfx
{

struct WindowLoop::Impl
{
    struct Entry
    {
        std::uint64_t id = 0u;
        std::uintptr_t nativeHandle = 0u;
        void const* windowId = nullptr;
        HWND hwnd = nullptr;
        std::shared_ptr<ResizeCallback> onResize;
        std::shared_ptr<CloseCallback> onClose;
        std::shared_ptr<UpdateCallback> onUpdate;
    };

    Impl() = default;
    ~Impl() = default;

    Impl(Impl const&) = delete;
    auto operator=(Impl const&) -> Impl& = delete;

    Impl(Impl&& rhs) noexcept
        : entries(std::move(rhs.entries))
        , nextId(rhs.nextId)
        , running(rhs.running)
        , stopRequested(rhs.stopRequested.load(std::memory_order_acquire))
        , runThreadId(rhs.runThreadId.load(std::memory_order_acquire))
    {}

    auto operator=(Impl&& rhs) noexcept -> Impl&
    {
        if (this != &rhs)
        {
            entries = std::move(rhs.entries);
            nextId = rhs.nextId;
            running = rhs.running;
            stopRequested.store(rhs.stopRequested.load(std::memory_order_acquire), std::memory_order_release);
            runThreadId.store(rhs.runThreadId.load(std::memory_order_acquire), std::memory_order_release);
        }
        return *this;
    }

    void pruneClosed() noexcept
    {
        std::vector<std::shared_ptr<CloseCallback>> closeCallbacks;
        std::erase_if(entries,
                      [&closeCallbacks](Entry& entry)
                      {
                          bool const isWindowAlive = ::IsWindow(entry.hwnd) != FALSE;
                          if (isWindowAlive)
                          {
                              return false;
                          }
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
            if (::IsWindow(entry.hwnd) != FALSE && entry.onUpdate)
            {
                ids.push_back(entry.id);
            }
        }

        for (std::uint64_t const id : ids)
        {
            if (stopRequested.load(std::memory_order_acquire))
            {
                break;
            }
            auto const it = conf::ranges::find_if(entries, [id](Entry const& entry) { return entry.id == id; });
            if (it != entries.end() && ::IsWindow(it->hwnd) != FALSE && it->onUpdate)
            {
                auto callback = it->onUpdate;
                (*callback)();
            }
        }
    }

    std::vector<Entry> entries;
    std::uint64_t nextId = 0u;
    bool running = false;
    std::atomic<bool> stopRequested{false};
    std::atomic<DWORD> runThreadId{0u};
};

WindowLoop::WindowLoop() = default;

WindowLoop::~WindowLoop() = default;

WindowLoop::WindowLoop(WindowLoop&&) noexcept = default;
auto WindowLoop::operator=(WindowLoop&&) noexcept -> WindowLoop& = default;

auto WindowLoop::addWindowImpl(std::uintptr_t const nativeHandle,
                               void* const /*nativeDisplay*/,
                               void const* const windowId,
                               ResizeCallback onResize,
                               CloseCallback onClose,
                               CloseCallback /*onDestroy*/,
                               UpdateCallback onUpdate) -> bool
{
    if (nativeHandle == 0u)
    {
        return false;
    }

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    HWND const hwnd = reinterpret_cast<HWND>(nativeHandle);
    if (hwnd == nullptr || ::IsWindow(hwnd) == FALSE)
    {
        return false;
    }

    auto const duplicate = conf::ranges::any_of(mImpl->entries, [nativeHandle](Impl::Entry const& entry) { return entry.nativeHandle == nativeHandle; });
    if (duplicate)
    {
        return false;
    }

    mImpl->entries.push_back(Impl::Entry{++mImpl->nextId,
                                         nativeHandle,
                                         windowId,
                                         hwnd,
                                         onResize ? std::make_shared<ResizeCallback>(std::move(onResize)) : nullptr,
                                         onClose ? std::make_shared<CloseCallback>(std::move(onClose)) : nullptr,
                                         onUpdate ? std::make_shared<UpdateCallback>(std::move(onUpdate)) : nullptr});
    return true;
}

auto WindowLoop::removeWindowImpl(std::uintptr_t const nativeHandle, void* const /*nativeDisplay*/, void const* const windowId) noexcept -> bool
{
    auto const it = conf::ranges::find_if(mImpl->entries,
                                          [nativeHandle, windowId](Impl::Entry const& entry)
                                          {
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
    mImpl->entries.erase(it);
    return true;
}

void WindowLoop::clear() noexcept
{
    mImpl->entries.clear();
}

auto WindowLoop::windowCount() const noexcept -> std::size_t
{
    return static_cast<std::size_t>(conf::ranges::count_if(mImpl->entries, [](Impl::Entry const& entry) { return ::IsWindow(entry.hwnd) != FALSE; }));
}

// LCOV_EXCL_START
auto WindowLoop::pollEvents() -> bool
{
    if (mImpl->entries.empty())
    {
        return false;
    }

    mImpl->stopRequested.store(false, std::memory_order_release);

    ::MSG msg{};
    while (::PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE) != FALSE)
    {
        if (msg.message == WM_QUIT)
        {
            mImpl->stopRequested.store(true, std::memory_order_release);
            break;
        }
        ::TranslateMessage(&msg);
        ::DispatchMessage(&msg);
    }

    mImpl->pruneClosed();
    if (!mImpl->stopRequested.load(std::memory_order_acquire) && !mImpl->entries.empty())
    {
        mImpl->invokeUpdates();
        mImpl->pruneClosed();
    }

    return !mImpl->stopRequested.load(std::memory_order_acquire) && !mImpl->entries.empty();
}

void WindowLoop::run()
{
    mImpl->pruneClosed();
    if (mImpl->entries.empty())
    {
        return;
    }

    mImpl->stopRequested.store(false, std::memory_order_release);
    mImpl->runThreadId.store(::GetCurrentThreadId(), std::memory_order_release);
    mImpl->running = true;
    auto const runningGuard = boost::scope::make_scope_exit(
        [this]() noexcept
        {
            mImpl->running = false;
            mImpl->runThreadId.store(0u, std::memory_order_release);
        });

    ::MSG msg{};
    while (!mImpl->stopRequested.load(std::memory_order_acquire) && !mImpl->entries.empty())
    {
        if (mImpl->hasUpdateCallbacks())
        {
            while (::PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE) != FALSE)
            {
                if (msg.message == WM_QUIT)
                {
                    mImpl->stopRequested.store(true, std::memory_order_release);
                    break;
                }
                ::TranslateMessage(&msg);
                ::DispatchMessage(&msg);
            }
            mImpl->pruneClosed();
            if (mImpl->stopRequested.load(std::memory_order_acquire) || mImpl->entries.empty())
            {
                break;
            }
            mImpl->invokeUpdates();
            mImpl->pruneClosed();
        }
        else
        {
            BOOL const result = ::GetMessage(&msg, nullptr, 0, 0);
            if (result <= 0)
            {
                break;
            }
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
            mImpl->pruneClosed();
        }
    }
}
// LCOV_EXCL_STOP

void WindowLoop::stop() noexcept
{
    mImpl->stopRequested.store(true, std::memory_order_release);
    DWORD const tid = mImpl->runThreadId.load(std::memory_order_acquire);
    if (tid != 0u)
    {
        (void)::PostThreadMessage(tid, WM_NULL, 0, 0);
    }
}

auto WindowLoop::isRunning() const noexcept -> bool
{
    return mImpl->running;
}

} // namespace morpheus::gfx
