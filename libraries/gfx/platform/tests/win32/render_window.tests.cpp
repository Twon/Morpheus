#include "morpheus/gfx/platform/concepts/render_window.hpp"
#include "morpheus/gfx/platform/win32/render_window.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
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

} // namespace morpheus::gfx::win32
