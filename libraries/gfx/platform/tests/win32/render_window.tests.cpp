#include "morpheus/gfx/platform/concepts/render_window.hpp"
#include "morpheus/gfx/platform/win32/render_window.hpp"
#include "morpheus/gfx/platform/window_loop.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>

namespace morpheus::gfx::win32
{

TEST_CASE("Ensure move construction of a win32 render window", "[morpheus.gfx.win32.render_window.construct.move]")
{
    STATIC_REQUIRE(gfx::concepts::RenderWindow<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_convertible_v<RenderWindow&&, RenderWindow>);

    RenderWindow::Config const config;
    auto result = RenderWindow::create(config);

    REQUIRE(result.has_value());

    RenderWindow window(std::move(result.value()));

    REQUIRE(!window.fullScreen());
    REQUIRE(window.width() == config.width);
    REQUIRE(window.height() == config.height);
    REQUIRE(window.colourDepth() == config.colourDepth);

    RenderWindow newWindow(std::move(window));
    REQUIRE(!newWindow.fullScreen());
    REQUIRE(newWindow.width() == config.width);
    REQUIRE(newWindow.height() == config.height);
    REQUIRE(newWindow.colourDepth() == config.colourDepth);
}

TEST_CASE("Ensure default construction of a win32 render window by defaulted config accessors", "[morpheus.gfx.win32.render_window]")
{
    RenderWindow::Config const config;
    auto result = RenderWindow::create(config);

    REQUIRE(result.has_value());

    RenderWindow window(std::move(result.value()));

    REQUIRE(!window.fullScreen());
    REQUIRE(window.width() == config.width);
    REQUIRE(window.height() == config.height);
    REQUIRE(window.colourDepth() == config.colourDepth);
    REQUIRE(IsWindowVisible(window.getHandle()));

    RECT rect;
    REQUIRE(GetClientRect(window.getHandle(), &rect));
    REQUIRE(window.width() == static_cast<std::int16_t>(rect.right - rect.left));
    REQUIRE(window.height() == static_cast<std::int16_t>(rect.bottom - rect.top));
}

TEST_CASE("Wrap an externally owned Win32 HWND without taking ownership", "[morpheus.gfx.win32.render_window.external]")
{
    SECTION("Rejects null and invalid window handles while preserving empty-brace Config creation")
    {
        auto defaultConfigResult = RenderWindow::create({});
        REQUIRE(defaultConfigResult.has_value());
        REQUIRE(defaultConfigResult->getHandle() != nullptr);

        auto nullResult = RenderWindow::attach(static_cast<RenderWindow::WindowHandle>(nullptr));
        REQUIRE_FALSE(nullResult.has_value());
        REQUIRE_FALSE(nullResult.error().empty());

        auto invalidHandle = reinterpret_cast<HWND>(static_cast<std::uintptr_t>(0xDEADBEEFu));
        auto invalidResult = RenderWindow::attach(invalidHandle);
        REQUIRE_FALSE(invalidResult.has_value());
        REQUIRE_FALSE(invalidResult.error().empty());
    }

    SECTION("Wraps an external HWND, preserves it on destruction, and tracks resize")
    {
        HINSTANCE const hInstance = ::GetModuleHandle(nullptr);
        constexpr char const* className = "MorpheusExternalWin32TestClass";
        ::WNDCLASSA wc{};
        wc.lpfnWndProc = ::DefWindowProcA;
        wc.cbWndExtra = sizeof(LONG_PTR);
        wc.hInstance = hInstance;
        wc.lpszClassName = className;
        ::RegisterClassA(&wc);

        RECT desiredClient{0, 0, 220, 140};
        DWORD const style = WS_OVERLAPPEDWINDOW;
        REQUIRE(::AdjustWindowRect(&desiredClient, style, FALSE) != 0);

        HWND const externalHwnd = ::CreateWindowA(className,
                                                  "External Win32 Window",
                                                  style,
                                                  CW_USEDEFAULT,
                                                  CW_USEDEFAULT,
                                                  desiredClient.right - desiredClient.left,
                                                  desiredClient.bottom - desiredClient.top,
                                                  nullptr,
                                                  nullptr,
                                                  hInstance,
                                                  nullptr);
        REQUIRE(externalHwnd != nullptr);
        REQUIRE(::IsWindow(externalHwnd) != 0);

        constexpr auto sentinel = static_cast<LONG_PTR>(0x12345678);
        ::SetWindowLongPtr(externalHwnd, 0, sentinel);
        REQUIRE(::GetWindowLongPtr(externalHwnd, 0) == sentinel);

        {
            auto wrappedResult = RenderWindow::attach(externalHwnd);
            REQUIRE(wrappedResult.has_value());

            RenderWindow wrapped(std::move(wrappedResult).value());
            REQUIRE(wrapped.getHandle() == externalHwnd);
            REQUIRE(::GetWindowLongPtr(externalHwnd, 0) == sentinel);
            REQUIRE(wrapped.getInstance() != nullptr);
            REQUIRE(wrapped.name() == "External Win32 Window");
            REQUIRE(wrapped.width() == 220u);
            REQUIRE(wrapped.height() == 140u);
            REQUIRE(wrapped.drawableWidth() == 220u);
            REQUIRE(wrapped.drawableHeight() == 140u);

            // Moving an externally wrapped window must not overwrite the external HWND's extra window data
            RenderWindow moved(std::move(wrapped));
            REQUIRE(moved.getHandle() == externalHwnd);
            REQUIRE(::GetWindowLongPtr(externalHwnd, 0) == sentinel);
            REQUIRE(wrapped.getHandle() == nullptr);
            REQUIRE(wrapped.drawableWidth() == 0u);
            REQUIRE(wrapped.drawableHeight() == 0u);

            RECT resizedClient{0, 0, 360, 240};
            REQUIRE(::AdjustWindowRect(&resizedClient, style, FALSE) != 0);
            REQUIRE(::SetWindowPos(externalHwnd,
                                   nullptr,
                                   0,
                                   0,
                                   resizedClient.right - resizedClient.left,
                                   resizedClient.bottom - resizedClient.top,
                                   SWP_NOMOVE | SWP_NOZORDER) != 0);
            moved.resize();
            REQUIRE(moved.width() == 360u);
            REQUIRE(moved.height() == 240u);

            // Closing an externally attached window must preserve the borrowed HWND
            REQUIRE_FALSE(moved.ownsHandle());
            moved.close();
            REQUIRE(moved.getHandle() == externalHwnd);
            REQUIRE(::IsWindow(externalHwnd) != 0);
        }

        // Caller still owns the external HWND and its extra window data after Morpheus RenderWindow is destroyed
        REQUIRE(::IsWindow(externalHwnd) != 0);
        REQUIRE(::GetWindowLongPtr(externalHwnd, 0) == sentinel);
        ::DestroyWindow(externalHwnd);
        ::UnregisterClassA(className, hInstance);
    }
}

namespace
{

[[nodiscard]] auto isMorpheusClassRegistered(HINSTANCE const hInstance) -> bool
{
    ::WNDCLASSA classInfo{};
    return ::GetClassInfoA(hInstance, detail::kWindowClassName, &classInfo) != FALSE;
}

[[nodiscard]] auto getWindowClassName(HWND const hWnd) -> std::string
{
    std::array<char, 256> buffer{};
    int const length = ::GetClassNameA(hWnd, buffer.data(), static_cast<int>(buffer.size()));
    return length > 0 ? std::string(buffer.data(), static_cast<std::size_t>(length)) : std::string{};
}

} // namespace

TEST_CASE("Multiple Win32 render windows share a single window class and remain independent", "[morpheus.gfx.win32.render_window.multi]")
{
    SECTION("Identical and case-variant window names share the Morpheus class and unregister when the last window closes")
    {
        RenderWindow::Config configA;
        configA.windowName = "Shared Class Window";
        configA.width = 240u;
        configA.height = 160u;
        configA.visible = false;

        RenderWindow::Config configB = configA;
        configB.width = 200u;
        configB.height = 140u;

        RenderWindow::Config configC = configA;
        configC.windowName = "shared class window";
        configC.width = 180u;
        configC.height = 120u;

        auto resultA = RenderWindow::create(configA);
        REQUIRE(resultA.has_value());
        auto resultB = RenderWindow::create(configB);
        REQUIRE(resultB.has_value());
        auto resultC = RenderWindow::create(configC);
        REQUIRE(resultC.has_value());

        std::optional<RenderWindow> winA(std::move(resultA).value());
        std::optional<RenderWindow> winB(std::move(resultB).value());
        std::optional<RenderWindow> winC(std::move(resultC).value());

        HINSTANCE const hInstance = winA->getInstance();
        REQUIRE(hInstance != nullptr);
        REQUIRE(isMorpheusClassRegistered(hInstance));

        REQUIRE(winA->getHandle() != nullptr);
        REQUIRE(winB->getHandle() != nullptr);
        REQUIRE(winC->getHandle() != nullptr);
        REQUIRE(winA->getHandle() != winB->getHandle());
        REQUIRE(winA->getHandle() != winC->getHandle());
        REQUIRE(winB->getHandle() != winC->getHandle());

        REQUIRE(getWindowClassName(winA->getHandle()) == detail::kWindowClassName);
        REQUIRE(getWindowClassName(winB->getHandle()) == detail::kWindowClassName);
        REQUIRE(getWindowClassName(winC->getHandle()) == detail::kWindowClassName);

        // Destroying the first window must keep the shared class registered for surviving siblings
        winA.reset();
        REQUIRE(isMorpheusClassRegistered(hInstance));
        REQUIRE(::IsWindow(winB->getHandle()) != FALSE);
        REQUIRE(::IsWindow(winC->getHandle()) != FALSE);

        // Explicitly closing the second window must keep the shared class registered while the third remains open
        winB->close();
        REQUIRE(winB->getHandle() == nullptr);
        REQUIRE(isMorpheusClassRegistered(hInstance));
        REQUIRE(::IsWindow(winC->getHandle()) != FALSE);

        // Closing the final window unregisters the shared class
        winB.reset();
        winC.reset();
        REQUIRE_FALSE(isMorpheusClassRegistered(hInstance));

        // Creating a subsequent window re-registers the shared class cleanly
        auto resultD = RenderWindow::create(configA);
        REQUIRE(resultD.has_value());
        std::optional<RenderWindow> winD(std::move(resultD).value());
        REQUIRE(isMorpheusClassRegistered(hInstance));
        REQUIRE(getWindowClassName(winD->getHandle()) == detail::kWindowClassName);

        winD.reset();
        REQUIRE_FALSE(isMorpheusClassRegistered(hInstance));
    }

    SECTION("Closing one window via WM_CLOSE keeps sibling windows responsive in WindowLoop")
    {
        RenderWindow::Config configA;
        configA.windowName = "Sibling Window";
        configA.width = 240u;
        configA.height = 160u;
        configA.visible = false;

        RenderWindow::Config configB = configA;
        configB.windowName = "sibling window";
        configB.width = 220u;
        configB.height = 150u;

        auto resultA = RenderWindow::create(configA);
        REQUIRE(resultA.has_value());
        auto resultB = RenderWindow::create(configB);
        REQUIRE(resultB.has_value());

        RenderWindow winA(std::move(resultA).value());
        RenderWindow winB(std::move(resultB).value());
        HINSTANCE const hInstance = winA.getInstance();

        gfx::WindowLoop loop;
        int updatesA = 0;
        int updatesB = 0;
        REQUIRE(loop.addWindow(winA, [&updatesA] { ++updatesA; }));
        REQUIRE(loop.addWindow(winB, [&updatesB] { ++updatesB; }));
        REQUIRE(loop.windowCount() == 2u);

        REQUIRE(loop.pollEvents());
        REQUIRE(updatesA == 1);
        REQUIRE(updatesB == 1);

        // Close window A via WM_CLOSE; window B must stay open and continue receiving updates and resize events
        REQUIRE(::PostMessage(winA.getHandle(), WM_CLOSE, 0, 0) != FALSE);
        REQUIRE(loop.pollEvents());
        REQUIRE(winA.getHandle() == nullptr);
        REQUIRE(::IsWindow(winB.getHandle()) != FALSE);
        REQUIRE(isMorpheusClassRegistered(hInstance));
        REQUIRE(loop.windowCount() == 1u);
        REQUIRE(updatesA == 1);
        REQUIRE(updatesB == 2);

        RECT resizedClient{0, 0, 320, 200};
        DWORD const style = static_cast<DWORD>(::GetWindowLongPtr(winB.getHandle(), GWL_STYLE));
        REQUIRE(::AdjustWindowRect(&resizedClient, style, FALSE) != FALSE);
        REQUIRE(::SetWindowPos(winB.getHandle(),
                               nullptr,
                               0,
                               0,
                               resizedClient.right - resizedClient.left,
                               resizedClient.bottom - resizedClient.top,
                               SWP_NOMOVE | SWP_NOZORDER) != FALSE);
        REQUIRE(loop.pollEvents());
        REQUIRE(winB.width() == 320u);
        REQUIRE(winB.height() == 200u);
        REQUIRE(updatesB == 3);

        // Closing the final window drains the loop and unregisters the shared class
        REQUIRE(::PostMessage(winB.getHandle(), WM_CLOSE, 0, 0) != FALSE);
        REQUIRE_FALSE(loop.pollEvents());
        REQUIRE(loop.empty());
        REQUIRE(winB.getHandle() == nullptr);
        REQUIRE_FALSE(isMorpheusClassRegistered(hInstance));
    }

    SECTION("Cross-thread close and destruction preserve class registration consistency")
    {
        RenderWindow::Config config;
        config.windowName = "Cross-Thread Teardown Window";
        config.width = 200u;
        config.height = 140u;
        config.visible = false;

        auto result = RenderWindow::create(config);
        REQUIRE(result.has_value());
        std::optional<RenderWindow> window(std::move(result).value());
        HINSTANCE const hInstance = window->getInstance();
        HWND const originalHwnd = window->getHandle();
        REQUIRE(isMorpheusClassRegistered(hInstance));

        // Calling close() from a worker thread schedules WM_CLOSE without prematurely dropping ownership or class registration
        std::thread([&window] { window->close(); }).join();
        REQUIRE(window->getHandle() == originalHwnd);
        REQUIRE(::IsWindow(originalHwnd) != FALSE);
        REQUIRE(isMorpheusClassRegistered(hInstance));

        // Destroying the RenderWindow on a worker thread detaches the pointer and schedules WM_CLOSE without breaking future creation
        std::thread([&window] { window.reset(); }).join();

        // Even before the creating thread drains the posted WM_CLOSE, creating a new window must succeed
        auto nextResult = RenderWindow::create(config);
        REQUIRE(nextResult.has_value());
        std::optional<RenderWindow> nextWindow(std::move(nextResult).value());
        REQUIRE(nextWindow->getHandle() != nullptr);

        // Drain the posted WM_CLOSE on the creating thread so the original HWND is destroyed
        ::MSG msg{};
        while (::PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE) != FALSE)
        {
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
        }
        REQUIRE(::IsWindow(originalHwnd) == FALSE);

        // Destroying the remaining window now unregisters the shared class cleanly
        nextWindow.reset();
        REQUIRE_FALSE(isMorpheusClassRegistered(hInstance));

        // Cross-thread destruction of the sole window unregisters the class as soon as WM_CLOSE is drained,
        // without requiring a subsequent acquire/release cycle
        auto soloResult = RenderWindow::create(config);
        REQUIRE(soloResult.has_value());
        std::optional<RenderWindow> soloWindow(std::move(soloResult).value());
        HWND const soloHwnd = soloWindow->getHandle();
        REQUIRE(isMorpheusClassRegistered(hInstance));

        std::thread([&soloWindow] { soloWindow.reset(); }).join();
        while (::PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE) != FALSE)
        {
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
        }
        REQUIRE(::IsWindow(soloHwnd) == FALSE);
        REQUIRE_FALSE(isMorpheusClassRegistered(hInstance));
    }
}

} // namespace morpheus::gfx::win32
