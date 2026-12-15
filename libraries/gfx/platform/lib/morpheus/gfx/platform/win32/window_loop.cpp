#include <morpheus/gfx/platform/window_loop.hpp>

#ifndef NOMINMAX
    #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

namespace morpheus::gfx
{

struct WindowLoop::Impl
{
    struct Entry
    {
        std::uintptr_t nativeHandle = 0u;
        HWND hwnd = nullptr;
        ResizeCallback onResize;
        UpdateCallback onUpdate;
    };

    void pruneClosed() noexcept
    {
        auto const it = std::remove_if(entries.begin(), entries.end(), [](Entry const& entry) { return ::IsWindow(entry.hwnd) == FALSE; });
        entries.erase(it, entries.end());
    }

    [[nodiscard]] auto hasUpdateCallbacks() const noexcept -> bool
    {
        return std::any_of(entries.begin(), entries.end(), [](Entry const& entry) { return static_cast<bool>(entry.onUpdate); });
    }

    void invokeUpdates()
    {
        for (std::size_t i = 0; i < entries.size() && running; ++i)
        {
            if (::IsWindow(entries[i].hwnd) != FALSE && entries[i].onUpdate)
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

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    HWND const hwnd = reinterpret_cast<HWND>(nativeHandle);
    if (hwnd == nullptr || ::IsWindow(hwnd) == FALSE)
    {
        return false;
    }

    auto const duplicate = std::any_of(mImpl->entries.begin(),
                                       mImpl->entries.end(),
                                       [nativeHandle](Impl::Entry const& entry) { return entry.nativeHandle == nativeHandle; });
    if (duplicate)
    {
        return false;
    }

    mImpl->entries.push_back(Impl::Entry{nativeHandle, hwnd, std::move(onResize), std::move(onUpdate)});
    return true;
}

auto WindowLoop::removeWindowImpl(std::uintptr_t const nativeHandle) noexcept -> bool
{
    if (nativeHandle == 0u || !mImpl)
    {
        return false;
    }

    auto const it = std::find_if(mImpl->entries.begin(),
                                 mImpl->entries.end(),
                                 [nativeHandle](Impl::Entry const& entry) { return entry.nativeHandle == nativeHandle; });
    if (it == mImpl->entries.end())
    {
        return false;
    }
    mImpl->entries.erase(it);
    return true;
}

void WindowLoop::clear() noexcept
{
    if (mImpl)
    {
        mImpl->entries.clear();
    }
}

auto WindowLoop::windowCount() const noexcept -> std::size_t
{
    if (!mImpl)
    {
        return 0u;
    }
    return static_cast<std::size_t>(
        std::count_if(mImpl->entries.begin(), mImpl->entries.end(), [](Impl::Entry const& entry) { return ::IsWindow(entry.hwnd) != FALSE; }));
}

// LCOV_EXCL_START
auto WindowLoop::pollEvents() -> bool
{
    if (!mImpl || mImpl->entries.empty())
    {
        return false;
    }

    bool const wasRunning = mImpl->running;
    mImpl->running = true;

    ::MSG msg{};
    while (::PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE) != FALSE)
    {
        if (msg.message == WM_QUIT)
        {
            mImpl->running = false;
            break;
        }
        ::TranslateMessage(&msg);
        ::DispatchMessage(&msg);
    }

    mImpl->pruneClosed();
    if (mImpl->running && !mImpl->entries.empty())
    {
        mImpl->invokeUpdates();
        mImpl->pruneClosed();
    }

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

    mImpl->running = true;
    ::MSG msg{};
    while (mImpl->running && !mImpl->entries.empty())
    {
        if (mImpl->hasUpdateCallbacks())
        {
            while (::PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE) != FALSE)
            {
                if (msg.message == WM_QUIT)
                {
                    mImpl->running = false;
                    break;
                }
                ::TranslateMessage(&msg);
                ::DispatchMessage(&msg);
            }
            mImpl->pruneClosed();
            if (!mImpl->running || mImpl->entries.empty())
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
    mImpl->running = false;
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
