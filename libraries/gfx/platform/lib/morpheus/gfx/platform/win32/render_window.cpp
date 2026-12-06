#include <morpheus/core/base/debugging.hpp>
#include <morpheus/core/conformance/format.hpp>
#include <morpheus/gfx/platform/win32/error.hpp>
#include <morpheus/gfx/platform/win32/render_window.hpp>

#include <libassert/assert.hpp>

#include <wil/resource.h>
#include <wil/win32_helpers.h>

#include <algorithm>
#include <limits>
#include <tuple>
#include <utility>

namespace morpheus::gfx::win32
{

namespace detail
{

void unregisterWindowClass(ATOM const classAtom) noexcept
{
    ::UnregisterClass(MAKEINTATOM(classAtom), wil::GetModuleInstanceHandle());
}

} // namespace detail

LRESULT WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);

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
        DEBUG_ASSERT(thisWindow, "Window32::WndProc() - Failed to get active window - WM_ACTIVATE");

        // Check if the window is active
        // thisWindow->SetActive( WA_ACTIVE == LOWORD(wParam) );
    }
    break;

    case WM_PAINT:
    {
        DEBUG_ASSERT(thisWindow, "Window32::WndProc() - Failed to get active window - WM_PAINT");
        //            if ( pThisWindow->IsActive() )
        {
            //                    thisWindow->PresentBackBuffer();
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
        DEBUG_ASSERT(thisWindow, "Window32::WndProc() - Failed to get active window - WM_ENTERSIZEMOVE");
        //            thisWindow->SetActive( false );
    }
    break;

    case WM_EXITSIZEMOVE:
    {
        DEBUG_ASSERT(thisWindow, "Window32::WndProc() - Failed to get active window - WM_EXITSIZEMOVE");
        //            pThisWindow->SetActive( true );

        //! @todo    Temp measure, find a better solution
        //            pThisWindow->ResizeWindow();
    }
    break;

    case WM_CLOSE:
    {
        DEBUG_ASSERT(thisWindow, "Window32::WndProc() - Failed to get active window - WM_CLOSE");
        // Shut down the relevant window
        //            pThisWindow->Destroy();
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
            if (thisWindow->fullScreen())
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

auto registerClass(HINSTANCE hInstance, std::string const& windowName) -> conf::exp::expected<detail::UniqueWindowClass, DWORD>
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
                          .lpszClassName = windowName.c_str()};

    // Register class with the game application details
    ATOM const classAtom = ::RegisterClass(&wcex);
    if (classAtom == 0)
    {
        return conf::exp::unexpected(GetLastError());
    }
    return detail::UniqueWindowClass{classAtom};
}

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
    auto const windowHandle = ::CreateWindow(config.windowName.c_str(),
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
    , mWindow(std::move(rhs.mWindow))
    , mResizeCallback(std::exchange(rhs.mResizeCallback, std::nullopt))
    , mOwnsHandle(std::exchange(rhs.mOwnsHandle, false))
{
    if (mOwnsHandle && mWindow != nullptr)
    {
        ::SetWindowLongPtr(mWindow, 0, reinterpret_cast<LONG_PTR>(this));
    }
}

RenderWindow& RenderWindow::operator=(RenderWindow&& rhs) noexcept
{
    if (this != &rhs)
    {
        releaseHandle();
        gfx::RenderWindow::operator=(std::move(rhs));
        mHInstance = std::exchange(rhs.mHInstance, std::nullopt);
        // Replace mWindow before mWindowClass so the old HWND is destroyed before its class is unregistered.
        mWindow = std::move(rhs.mWindow);
        mWindowClass = std::move(rhs.mWindowClass);
        mResizeCallback = std::exchange(rhs.mResizeCallback, std::nullopt);
        mOwnsHandle = std::exchange(rhs.mOwnsHandle, false);
        if (mOwnsHandle && mWindow != nullptr)
        {
            ::SetWindowLongPtr(mWindow, 0, reinterpret_cast<LONG_PTR>(this));
        }
    }
    return *this;
}

void RenderWindow::onNativeWindowDestroyed(HWND const hWnd) noexcept
{
    if (mWindow.get() == hWnd)
    {
        (void)mWindow.release();
    }
}

void RenderWindow::releaseHandle() noexcept
{
    if (mOwnsHandle)
    {
        if (HWND const hWnd = std::exchange(mWindow, nullptr); hWnd != nullptr)
        {
            ::DestroyWindow(hWnd);
        }
        if (mHInstance && !mWindowName.empty())
        {
            ::UnregisterClass(mWindowName.c_str(), *mHInstance);
        }
    }
    mWindow = nullptr;
    mHInstance.reset();
    mOwnsHandle = false;
}

auto RenderWindow::create(Config const& config) -> Expected
{
    using RegisteredComponents = std::tuple<WindowPlacement, detail::UniqueWindowClass>;
    using CreatedComponents = std::tuple<WindowPlacement, detail::UniqueWindowClass, HWND>;

    HINSTANCE const hInstance = wil::GetModuleInstanceHandle();
    RenderWindow thisWindow(config);

    auto const registerClassAndIgnoreDuplicates = [&config, hInstance](WindowPlacement placement) -> conf::exp::expected<RegisteredComponents, std::string>
    {
        auto const makeTuple = [&placement](detail::UniqueWindowClass classAtom) -> RegisteredComponents
        { return RegisteredComponents{std::move(placement), std::move(classAtom)}; };
        auto const ignoreAlreadyRegistered = [&placement](DWORD error) -> conf::exp::expected<RegisteredComponents, DWORD>
        {
            if (error == ERROR_CLASS_ALREADY_EXISTS)
            {
                return RegisteredComponents{std::move(placement), detail::UniqueWindowClass{}};
            }
            return conf::exp::unexpected(error);
        };
        auto const toString = [](DWORD error) -> std::string { return GetLastErrorString(error); };

        return registerClass(hInstance, config.windowName).transform(makeTuple).or_else(ignoreAlreadyRegistered).transform_error(toString);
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

    auto components = resolveWindowPlacement(config).and_then(registerClassAndIgnoreDuplicates).and_then(constructWindow);

    if (!components)
    {
        return conf::exp::unexpected(components.error());
    }

    auto [placement, classAtom, hWnd] = std::move(components.value());
    thisWindow.mMonitor = std::move(placement.monitor);
    thisWindow.mHInstance = hInstance;
    thisWindow.mWindowClass = std::move(classAtom);
    thisWindow.mWindow.reset(hWnd);
    thisWindow.mOwnsHandle = true;
    return Expected(std::move(thisWindow));
}

auto RenderWindow::create(WindowHandle const window, Config const& config) -> Expected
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
        if (clientWidth > 0 && clientHeight > 0)
        {
            resolvedConfig.width = static_cast<std::uint16_t>(std::clamp<LONG>(clientWidth, 0, maxCoord));
            resolvedConfig.height = static_cast<std::uint16_t>(std::clamp<LONG>(clientHeight, 0, maxCoord));
        }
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
    thisWindow.mWindow = window;
    thisWindow.mOwnsHandle = false;
    return Expected(std::move(thisWindow));
}

bool RenderWindow::visible() const noexcept
{
    // If only it where this simple, IsWindowVisible only queries the status flag, not if it is actually visible: https://stackoverflow.com/a/6269768/4764531
    return mWindow != nullptr && ::IsWindowVisible(mWindow) == TRUE;
}

bool RenderWindow::hasFocus() const noexcept
{
    if (mWindow == nullptr)
    {
        return false;
    }
    return ::GetForegroundWindow() == mWindow || ::GetFocus() == mWindow;
}

auto RenderWindow::backingScaleFactor() const noexcept -> double
{
    if (mWindow == nullptr)
    {
        return 1.0;
    }
    if (auto const hdc = wil::unique_hdc_window{::GetDC(mWindow)}; hdc != nullptr)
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
    return mWindow != nullptr ? static_cast<std::uint32_t>(width()) : 0u;
}

auto RenderWindow::drawableHeight() const noexcept -> std::uint32_t
{
    return mWindow != nullptr ? static_cast<std::uint32_t>(height()) : 0u;
}

void RenderWindow::show()
{
    if (mWindow == nullptr)
    {
        return;
    }
    ::ShowWindow(mWindow, SW_SHOW);
    ::SetForegroundWindow(mWindow);
}

void RenderWindow::resize()
{
    if (!mWindow || ::IsIconic(mWindow.get()) != FALSE)
    {
        return;
    }

    RECT windowRect{};
    // Get the current starting X and Y positions of the window relative to its monitor
    ::GetWindowRect(mWindow, &windowRect);
    LONG originX = 0;
    LONG originY = 0;
    if (HMONITOR const hMonitor = ::MonitorFromWindow(mWindow, MONITOR_DEFAULTTONEAREST))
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
    ::GetClientRect(mWindow.get(), &windowRect);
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

// LCOV_EXCL_START
void RenderWindow::run()
{
    HWND const hWnd = mWindow.get();
    if (hWnd == nullptr)
    {
        return;
    }

    ::MSG msg{};
    while (::IsWindow(hWnd) != FALSE)
    {
        BOOL const result = ::GetMessage(&msg, nullptr, 0, 0);
        if (result <= 0)
        {
            break;
        }
        ::TranslateMessage(&msg);
        ::DispatchMessage(&msg);
    }
}
// LCOV_EXCL_STOP

} // namespace morpheus::gfx::win32
