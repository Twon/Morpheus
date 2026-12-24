#include <morpheus/core/base/debugging.hpp>
#include <morpheus/core/conformance/format.hpp>
#include <morpheus/gfx/platform/win32/error.hpp>
#include <morpheus/gfx/platform/win32/render_window.hpp>

#include <libassert/assert.hpp>

#include <wil/resource.h>
#include <wil/win32_helpers.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <mutex>
#include <tuple>
#include <utility>

namespace morpheus::gfx::win32
{

LRESULT WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);

namespace detail
{

namespace
{

struct SharedWindowClassState
{
    std::mutex mutex;
    ATOM atom = 0;
    HINSTANCE hInstance = nullptr;
    std::size_t refCount = 0u;
};

[[nodiscard]] auto sharedWindowClassState() noexcept -> SharedWindowClassState&
{
    static SharedWindowClassState state;
    return state;
}

} // namespace

auto acquireWindowClass(HINSTANCE const hInstance) -> conf::exp::expected<SharedWindowClass, DWORD>
{
    auto& state = sharedWindowClassState();
    std::scoped_lock const lock{state.mutex};
    if (state.atom == 0)
    {
        ::WNDCLASS const wcex{.style = CS_OWNDC,
                              .lpfnWndProc = WndProc,
                              .cbClsExtra = 0,
                              .cbWndExtra = sizeof(RenderWindow*), // Reserve space for the Window pointer returned by GetWindowLong
                              .hInstance = hInstance,
                              .hIcon = ::LoadIcon(nullptr, IDI_APPLICATION),
                              .hCursor = ::LoadCursor(nullptr, IDC_ARROW),
                              .hbrBackground = (HBRUSH)(COLOR_WINDOW + 1),
                              .lpszMenuName = nullptr,
                              .lpszClassName = kWindowClassName};

        ATOM const classAtom = ::RegisterClass(&wcex);
        if (classAtom == 0)
        {
            return conf::exp::unexpected(::GetLastError());
        }
        state.atom = classAtom;
        state.hInstance = hInstance;
    }
    ++state.refCount;
    return SharedWindowClass{state.atom};
}

void tryUnregisterWindowClassIfUnused() noexcept
{
    auto& state = sharedWindowClassState();
    std::scoped_lock const lock{state.mutex};
    if (state.refCount == 0u && state.atom != 0)
    {
        if (::UnregisterClass(MAKEINTATOM(state.atom), state.hInstance) != FALSE || ::GetLastError() == ERROR_CLASS_DOES_NOT_EXIST)
        {
            state.atom = 0;
            state.hInstance = nullptr;
        }
    }
}

void releaseWindowClass(ATOM const classAtom) noexcept
{
    if (classAtom == 0)
    {
        return;
    }

    auto& state = sharedWindowClassState();
    std::scoped_lock const lock{state.mutex};
    if (state.refCount == 0u || state.atom != classAtom)
    {
        return;
    }

    --state.refCount;
    if (state.refCount == 0u)
    {
        // Only clear the cached registration if UnregisterClass actually succeeded (or the class is already gone).
        // If another HWND of this class is still alive (ERROR_CLASS_HAS_WINDOWS, e.g. pending cross-thread teardown),
        // retain state.atom so subsequent acquireWindowClass() calls reuse it instead of failing with ERROR_CLASS_ALREADY_EXISTS.
        if (::UnregisterClass(MAKEINTATOM(state.atom), state.hInstance) != FALSE || ::GetLastError() == ERROR_CLASS_DOES_NOT_EXIST)
        {
            state.atom = 0;
            state.hInstance = nullptr;
        }
    }
}

} // namespace detail

namespace
{

bool HandlePowerBroadCast(WPARAM wParam, LPARAM /*lParam*/)
{
    switch (wParam)
    {

        //    At this point the application should save any data for open network
        //    connections, file, etc and prepare to go into suspended mode.
    case PBT_APMQUERYSUSPEND:
    {
    }
    break;

    case PBT_APMRESUMESUSPEND:
    {
    }
    break;

    // Looks like the computers battery is getting low, should probably save any essential data
    // and auto save the application state so that the user can resume the game from the current
    // position.
    case PBT_APMBATTERYLOW:
    {
    }
    break;
    default:
        break;
    }

    return true;
}

} // namespace

LRESULT WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    RenderWindow* thisWindow = nullptr;

    if (message != WM_CREATE)
    {
        // Get the pointer to the active window specified by hWnd
        thisWindow = reinterpret_cast<RenderWindow*>(GetWindowLongPtr(hWnd, 0));
    }

    // Handle possible windows messages
    switch (message)
    {
    /// Handle the initial case of creating the window
    case WM_CREATE:
    {
        LPCREATESTRUCT pCreateStruct = reinterpret_cast<LPCREATESTRUCT>(lParam);
        thisWindow = reinterpret_cast<RenderWindow*>(pCreateStruct->lpCreateParams);

        DEBUG_ASSERT(thisWindow, "Window32::WndProc() - Failed to create window");

        // Store pointer in window user data area
        ::SetWindowLongPtr(hWnd, 0, reinterpret_cast<LONG_PTR>(thisWindow));
        //            thisWindow->SetActive( true );
    }
    break;

    ///    Handle activation or deactivation of the window
    case WM_ACTIVATE:
    {
        // thisWindow may be null after detachment during teardown; tolerate detached windows cleanly.
        if (thisWindow != nullptr)
        {
            // Check if the window is active
            // thisWindow->SetActive( WA_ACTIVE == LOWORD(wParam) );
        }
    }
    break;

    case WM_PAINT:
    {
        if (thisWindow != nullptr)
        {
            // if ( thisWindow->IsActive() )
            {
                // thisWindow->PresentBackBuffer();
            }
        }
    }
    break;

    case WM_SIZE:
    {
        if (thisWindow != nullptr)
        {
            thisWindow->resize();
        }
    }
    break;

    case WM_MOVE:
    {
    }
    break;

    case WM_KEYDOWN:
    {
        switch (wParam)
        {
        case 'T':
        case 't':
            //                    thisWindow->ToggleFullScreen();
            break;
        }
    }
    break;

    case WM_COMMAND:
    {
    }
    break;

    case WM_ENTERSIZEMOVE:
    {
        if (thisWindow != nullptr)
        {
            // thisWindow->SetActive( false );
        }
    }
    break;

    case WM_EXITSIZEMOVE:
    {
        if (thisWindow != nullptr)
        {
            // thisWindow->SetActive( true );

            //! @todo    Temp measure, find a better solution
            // thisWindow->ResizeWindow();
        }
    }
    break;

    case WM_CLOSE:
    {
        // If the RenderWindow was already detached (e.g. cross-thread destructor), destroy the HWND
        // synchronously here and retry unregistering the shared class once DestroyWindow completes.
        if (thisWindow == nullptr)
        {
            ::DestroyWindow(hWnd);
            detail::tryUnregisterWindowClassIfUnused();
            return 0;
        }
    }
    break;

    case WM_POWERBROADCAST:
    {
        HandlePowerBroadCast(wParam, lParam);
    }
    break;

    case WM_DISPLAYCHANGE:
    {
    }
    break;

    case WM_DEVICECHANGE:
    {
    }
    break;

    case WM_SYSCOMMAND:
    {
        // Prevent moving/sizing and power loss in full screen mode
        switch (wParam)
        {
        case SC_MOVE:
        case SC_SIZE:
        case SC_MAXIMIZE:
        case SC_KEYMENU:
        case SC_MONITORPOWER:
            if (thisWindow != nullptr && thisWindow->fullScreen())
                return 1;
            break;
        }
    }
    break;

    case WM_DESTROY:
    {
    }
    break;

    case WM_NCDESTROY:
    {
        ::SetWindowLongPtr(hWnd, 0, 0);
        if (thisWindow != nullptr)
        {
            thisWindow->onNativeWindowDestroyed(hWnd);
        }
    }
    break;

    default:
        break;
    }

    return ::DefWindowProc(hWnd, message, wParam, lParam);
}

namespace
{

struct WindowPlacement
{
    Monitor::PixelDiff x = 0;
    Monitor::PixelDiff y = 0;
    int width = 0;
    int height = 0;
    DWORD style = 0;
    std::optional<Monitor> monitor;
};

auto createWindow(RenderWindow::Config const& config, RenderWindow& window, WindowPlacement const& placement, HINSTANCE hInstance)
    -> conf::exp::expected<HWND, std::string>
{
    auto const windowHandle = ::CreateWindow(detail::kWindowClassName,
                                             config.windowName.c_str(),
                                             placement.style,
                                             placement.x,
                                             placement.y,
                                             placement.width,
                                             placement.height,
                                             nullptr,
                                             nullptr,
                                             hInstance,
                                             &window);
    if (!windowHandle)
    {
        return conf::exp::unexpected(GetLastErrorString(GetLastError()));
    }
    return windowHandle;
}

auto resolveWindowPlacement(RenderWindow::Config const& config) -> conf::exp::expected<WindowPlacement, std::string>
{
    auto const monitors = gfx::enumerateMonitors();

    auto const targetMonitor = resolveMonitor(config.monitor, monitors);
    if (config.monitor.has_value() && !targetMonitor.has_value())
    {
        return conf::exp::unexpected(conf::fmt::format("Requested monitor '{}' was not found", config.monitor->name()));
    }

    // The style of the window depends on the selected settings of our window.
    DWORD dwWindowStyle = config.visible ? WS_VISIBLE : 0;

    // Select the appropriate setting for full screen or windowed mode
    if (config.fullScreen)
    {
        dwWindowStyle |= WS_POPUP;

        auto const rect = calculateWindowRect(config, targetMonitor);
        return WindowPlacement{rect.x, rect.y, static_cast<int>(rect.width), static_cast<int>(rect.height), dwWindowStyle, targetMonitor};
    }

    // Set up windowed information
    dwWindowStyle |= WS_OVERLAPPEDWINDOW;

    Monitor::PixelDiff const monX = targetMonitor.has_value() ? targetMonitor->startX() : 0;
    Monitor::PixelDiff const monY = targetMonitor.has_value() ? targetMonitor->startY() : 0;
    int const screenWidth =
        (targetMonitor.has_value() && targetMonitor->width() > 0) ? static_cast<int>(targetMonitor->width()) : ::GetSystemMetrics(SM_CXSCREEN);
    int const screenHeight =
        (targetMonitor.has_value() && targetMonitor->height() > 0) ? static_cast<int>(targetMonitor->height()) : ::GetSystemMetrics(SM_CYSCREEN);

    // We need to adjust the window rectangle to ensure the client is the
    // requested size and takes the size of the window border into account.
    RECT wndRect = {0, 0, static_cast<LONG>(config.width), static_cast<LONG>(config.height)};
    if (!::AdjustWindowRect(&wndRect, dwWindowStyle, FALSE))
    {
        return conf::exp::unexpected(GetLastErrorString(GetLastError()));
    }

    int const adjustedWidth = static_cast<int>(wndRect.right - wndRect.left);
    int const adjustedHeight = static_cast<int>(wndRect.bottom - wndRect.top);
    int const clampedWidth = screenWidth > 0 ? std::min(adjustedWidth, screenWidth) : adjustedWidth;
    int const clampedHeight = screenHeight > 0 ? std::min(adjustedHeight, screenHeight) : adjustedHeight;

    // If the window is going to go off the right or bottom of the target monitor,
    // clamp its monitor-relative origin so that it stays on the monitor.
    int const maxRelX = std::max(0, screenWidth - clampedWidth);
    int const maxRelY = std::max(0, screenHeight - clampedHeight);
    int const relX = screenWidth > 0 ? std::min<int>(config.startX, maxRelX) : static_cast<int>(config.startX);
    int const relY = screenHeight > 0 ? std::min<int>(config.startY, maxRelY) : static_cast<int>(config.startY);

    return WindowPlacement{monX + relX, monY + relY, clampedWidth, clampedHeight, dwWindowStyle, targetMonitor};
}

} // namespace

RenderWindow::RenderWindow(RenderWindow&& rhs) noexcept
    : gfx::RenderWindow(std::move(rhs))
    , mHInstance(std::exchange(rhs.mHInstance, std::nullopt))
    , mWindowClass(std::move(rhs.mWindowClass))
    , mWindow(std::exchange(rhs.mWindow, detail::MaybeOwnedHwnd{}))
    , mResizeCallback(std::exchange(rhs.mResizeCallback, std::nullopt))
{
    setWindowLongPtrIfOwned();
}

RenderWindow& RenderWindow::operator=(RenderWindow&& rhs) noexcept
{
    if (this != &rhs)
    {
        mResizeCallback.reset();
        // Destroy any previously owned HWND before replacing mWindowClass so the window is torn down before its class is unregistered.
        destroyOwnedWindow(true);
        mWindow = std::exchange(rhs.mWindow, detail::MaybeOwnedHwnd{});
        mWindowClass = std::move(rhs.mWindowClass);
        mHInstance = std::exchange(rhs.mHInstance, std::nullopt);
        gfx::RenderWindow::operator=(std::move(rhs));
        mResizeCallback = std::exchange(rhs.mResizeCallback, std::nullopt);
        setWindowLongPtrIfOwned();
    }
    return *this;
}

RenderWindow::~RenderWindow() noexcept
{
    destroyOwnedWindow(true);
}

void RenderWindow::setWindowLongPtrIfOwned() noexcept
{
    if (auto const* const owned = std::get_if<wil::unique_hwnd>(&mWindow); owned != nullptr && *owned)
    {
        ::SetWindowLongPtr(owned->get(), 0, reinterpret_cast<LONG_PTR>(this));
    }
}

void RenderWindow::onNativeWindowDestroyed(HWND const hWnd) noexcept
{
    if (auto* const owned = std::get_if<wil::unique_hwnd>(&mWindow); owned != nullptr && owned->get() == hWnd)
    {
        (void)owned->release();
    }
}

auto RenderWindow::create(Config const& config) -> Expected
{
    using RegisteredComponents = std::tuple<WindowPlacement, detail::SharedWindowClass>;
    using CreatedComponents = std::tuple<WindowPlacement, detail::SharedWindowClass, HWND>;

    HINSTANCE const hInstance = wil::GetModuleInstanceHandle();
    RenderWindow thisWindow(config);

    auto const acquireSharedClass = [hInstance](WindowPlacement placement) -> conf::exp::expected<RegisteredComponents, std::string>
    {
        auto const makeTuple = [&placement](detail::SharedWindowClass classAtom) -> RegisteredComponents
        { return RegisteredComponents{std::move(placement), std::move(classAtom)}; };
        auto const toString = [](DWORD const error) -> std::string { return GetLastErrorString(error); };

        return detail::acquireWindowClass(hInstance).transform(makeTuple).transform_error(toString);
    };

    auto const constructWindow = [&config, &thisWindow, hInstance](RegisteredComponents&& registered) -> conf::exp::expected<CreatedComponents, std::string>
    {
        auto [placement, classAtom] = std::move(registered);
        auto windowResult = createWindow(config, thisWindow, placement, hInstance);
        if (!windowResult)
        {
            return conf::exp::unexpected(std::move(windowResult).error());
        }
        return CreatedComponents{std::move(placement), std::move(classAtom), windowResult.value()};
    };

    auto components = resolveWindowPlacement(config).and_then(acquireSharedClass).and_then(constructWindow);

    if (!components)
    {
        return conf::exp::unexpected(components.error());
    }

    auto [placement, classAtom, hWnd] = std::move(components.value());
    thisWindow.mMonitor = std::move(placement.monitor);
    thisWindow.mHInstance = hInstance;
    thisWindow.mWindowClass = std::move(classAtom);
    thisWindow.mWindow.emplace<wil::unique_hwnd>(hWnd);
    return Expected(std::move(thisWindow));
}

auto RenderWindow::attach(WindowHandle const window, Config const& config) -> Expected
{
    if (window == nullptr || !::IsWindow(window))
    {
        return conf::exp::unexpected(std::string{"Failed to wrap Win32 window handle: handle is null or not a valid window"});
    }

    Config resolvedConfig = config;
    auto const maxCoord = static_cast<LONG>(std::numeric_limits<std::uint16_t>::max());

    RECT clientRect{};
    if (::GetClientRect(window, &clientRect))
    {
        LONG const clientWidth = clientRect.right - clientRect.left;
        LONG const clientHeight = clientRect.bottom - clientRect.top;
        resolvedConfig.width = static_cast<std::uint16_t>(std::clamp<LONG>(clientWidth, 0, maxCoord));
        resolvedConfig.height = static_cast<std::uint16_t>(std::clamp<LONG>(clientHeight, 0, maxCoord));
    }

    if (int const titleLength = ::GetWindowTextLengthA(window); titleLength > 0)
    {
        std::string title(static_cast<std::size_t>(titleLength) + 1u, '\0');
        int const copied = ::GetWindowTextA(window, title.data(), static_cast<int>(title.size()));
        if (copied > 0)
        {
            title.resize(static_cast<std::size_t>(copied));
            resolvedConfig.windowName = std::move(title);
        }
    }

    resolvedConfig.visible = (::IsWindowVisible(window) == TRUE);

    std::optional<Monitor> resolvedMonitor;
    RECT windowRect{};
    if (::GetWindowRect(window, &windowRect))
    {
        LONG originX = 0;
        LONG originY = 0;
        if (HMONITOR const hMonitor = ::MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST))
        {
            MONITORINFOEXA info{};
            info.cbSize = sizeof(info);
            if (::GetMonitorInfoA(hMonitor, &info))
            {
                originX = info.rcMonitor.left;
                originY = info.rcMonitor.top;
                resolvedMonitor = Monitor{std::string(info.szDevice),
                                          static_cast<Monitor::PixelDiff>(info.rcMonitor.left),
                                          static_cast<Monitor::PixelDiff>(info.rcMonitor.top),
                                          static_cast<Monitor::Pixels>(info.rcMonitor.right - info.rcMonitor.left),
                                          static_cast<Monitor::Pixels>(info.rcMonitor.bottom - info.rcMonitor.top),
                                          (info.dwFlags & MONITORINFOF_PRIMARY) != 0};
            }
        }
        resolvedConfig.startX = static_cast<std::uint16_t>(std::clamp<LONG>(windowRect.left - originX, 0, maxCoord));
        resolvedConfig.startY = static_cast<std::uint16_t>(std::clamp<LONG>(windowRect.top - originY, 0, maxCoord));
    }

    auto hInstance = reinterpret_cast<HINSTANCE>(::GetWindowLongPtr(window, GWLP_HINSTANCE));
    if (hInstance == nullptr)
    {
        hInstance = ::GetModuleHandle(nullptr);
    }

    RenderWindow thisWindow(resolvedConfig);
    thisWindow.mMonitor = std::move(resolvedMonitor);
    thisWindow.mHInstance = hInstance;
    thisWindow.mWindow.emplace<HWND>(window);
    return Expected(std::move(thisWindow));
}

bool RenderWindow::visible() const noexcept
{
    // If only it where this simple, IsWindowVisible only queries the status flag, not if it is actually visible: https://stackoverflow.com/a/6269768/4764531
    HWND const hWnd = getHandle();
    return hWnd != nullptr && ::IsWindowVisible(hWnd) == TRUE;
}

bool RenderWindow::hasFocus() const noexcept
{
    HWND const hWnd = getHandle();
    if (hWnd == nullptr)
    {
        return false;
    }
    return ::GetForegroundWindow() == hWnd || ::GetFocus() == hWnd;
}

auto RenderWindow::backingScaleFactor() const noexcept -> double
{
    HWND const hWnd = getHandle();
    if (hWnd == nullptr)
    {
        return 1.0;
    }
    if (auto const hdc = wil::unique_hdc_window{::GetDC(hWnd)}; hdc != nullptr)
    {
        int const dpiX = ::GetDeviceCaps(hdc.get(), LOGPIXELSX);
        if (dpiX > 0)
        {
            return static_cast<double>(dpiX) / 96.0;
        }
    }
    return 1.0;
}

auto RenderWindow::drawableWidth() const noexcept -> std::uint32_t
{
    return getHandle() != nullptr ? static_cast<std::uint32_t>(width()) : 0u;
}

auto RenderWindow::drawableHeight() const noexcept -> std::uint32_t
{
    return getHandle() != nullptr ? static_cast<std::uint32_t>(height()) : 0u;
}

void RenderWindow::show()
{
    HWND const hWnd = getHandle();
    if (hWnd == nullptr)
    {
        return;
    }
    ::ShowWindow(hWnd, SW_SHOW);
    ::SetForegroundWindow(hWnd);
}

void RenderWindow::resize()
{
    HWND const hWnd = getHandle();
    if (hWnd == nullptr || ::IsIconic(hWnd) != FALSE)
    {
        return;
    }

    RECT windowRect{};
    // Get the current starting X and Y positions of the window relative to its monitor
    ::GetWindowRect(hWnd, &windowRect);
    LONG originX = 0;
    LONG originY = 0;
    if (HMONITOR const hMonitor = ::MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST))
    {
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (::GetMonitorInfo(hMonitor, &info))
        {
            originX = info.rcMonitor.left;
            originY = info.rcMonitor.top;
        }
    }
    auto const maxCoord = static_cast<LONG>(std::numeric_limits<std::uint16_t>::max());
    mStartX = static_cast<std::uint16_t>(std::clamp<LONG>(windowRect.left - originX, 0, maxCoord));
    mStartY = static_cast<std::uint16_t>(std::clamp<LONG>(windowRect.top - originY, 0, maxCoord));

    // Get the width and height of the drawable area
    ::GetClientRect(hWnd, &windowRect);
    auto const newWidth = static_cast<std::uint16_t>(std::clamp<LONG>(windowRect.right - windowRect.left, 0, maxCoord));
    auto const newHeight = static_cast<std::uint16_t>(std::clamp<LONG>(windowRect.bottom - windowRect.top, 0, maxCoord));

    // If the width and height have not changed then we have nothing to do
    if ((width() == newWidth) && (height() == newHeight))
    {
        return;
    }

    // We need to save the new width and height
    mWidth = newWidth;
    mHeight = newHeight;

    debugPrint(conf::fmt::format("Window <{}> is at start <{}, {}> with dimensions <{}, {}>\n", mWindowName, mStartX, mStartY, mWidth, mHeight));

    if (mResizeCallback.has_value())
    {
        (*mResizeCallback)();
    }
}

void RenderWindow::destroyOwnedWindow(bool const isDestructor) noexcept
{
    auto* const owned = std::get_if<wil::unique_hwnd>(&mWindow);
    if (owned == nullptr)
    {
        return;
    }

    if (HWND const hWnd = owned->get(); hWnd != nullptr)
    {
        DWORD const ownerThreadId = ::GetWindowThreadProcessId(hWnd, nullptr);
        if (ownerThreadId == ::GetCurrentThreadId())
        {
            ::SetWindowLongPtr(hWnd, 0, 0);
            if (::DestroyWindow(hWnd) != FALSE || ::IsWindow(hWnd) == FALSE)
            {
                (void)owned->release();
                mWindowClass.reset();
            }
            else if (isDestructor)
            {
                (void)owned->release();
                mWindowClass.reset();
            }
            return;
        }

        // Win32 rejects DestroyWindow from a non-owning thread; schedule closure on the creating thread instead.
        if (isDestructor)
        {
            ::SetWindowLongPtr(hWnd, 0, 0);
            (void)owned->release();
            (void)::PostMessage(hWnd, WM_CLOSE, 0, 0);
            mWindowClass.reset();
        }
        else
        {
            // Retain ownership and the class reference until the creating thread processes WM_CLOSE / WM_NCDESTROY.
            (void)::PostMessage(hWnd, WM_CLOSE, 0, 0);
        }
        return;
    }

    mWindowClass.reset();
}

void RenderWindow::close() noexcept
{
    destroyOwnedWindow(false);
}

} // namespace morpheus::gfx::win32
