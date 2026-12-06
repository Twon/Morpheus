#include "morpheus/gfx/platform/concepts/render_window.hpp"
#include "morpheus/gfx/platform/x11/render_window.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <string_view>
#include <type_traits>
#include <utility>

namespace morpheus::gfx::x11
{

TEST_CASE("Ensure move construction of a x11 render window", "[morpheus.gfx.x11.render_window.construct.move]")
{
    STATIC_REQUIRE(gfx::concepts::RenderWindow<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_destructible_v<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_convertible_v<RenderWindow&&, RenderWindow>);

    RenderWindow::Config config;
    config.visible = false;

    auto result = RenderWindow::create(config);
    if (std::getenv("DISPLAY") != nullptr)
    {
        INFO("RenderWindow::create error: " << (result.has_value() ? std::string_view{} : std::string_view{result.error()}));
        REQUIRE(result.has_value());
    }

    if (result.has_value())
    {
        RenderWindow window(std::move(result).value());
        auto const originalHandle = window.getHandle();
        REQUIRE(originalHandle != RenderWindow::WindowHandle{});
        REQUIRE(window.getDisplay() != nullptr);
        REQUIRE(window.name() == config.windowName);
        REQUIRE(!window.fullScreen());
        REQUIRE(window.width() == config.width);
        REQUIRE(window.height() == config.height);
        REQUIRE(window.colourDepth() == config.colourDepth);
        REQUIRE(window.startX() == config.startX);
        REQUIRE(window.startY() == config.startY);
        REQUIRE(window.backingScaleFactor() >= 1.0);
        REQUIRE(window.drawableWidth() == config.width);
        REQUIRE(window.drawableHeight() == config.height);
        (void)window.refreshRate();
        (void)window.monitor();
        (void)window.visible();
        (void)window.hasFocus();

        window.resize();
        window.show();

        RenderWindow newWindow(std::move(window));
        REQUIRE(newWindow.getHandle() == originalHandle);
        REQUIRE(window.getHandle() == RenderWindow::WindowHandle{});
        REQUIRE(window.getDisplay() == nullptr);
        REQUIRE_FALSE(window.visible());
        REQUIRE_FALSE(window.hasFocus());
        REQUIRE(window.drawableWidth() == 0u);
        REQUIRE(window.drawableHeight() == 0u);
        window.show();
        window.resize();

        REQUIRE(!newWindow.fullScreen());
        REQUIRE(newWindow.width() == config.width);
        REQUIRE(newWindow.height() == config.height);
        REQUIRE(newWindow.colourDepth() == config.colourDepth);

        auto& selfRef = newWindow;
        newWindow = std::move(selfRef);
        REQUIRE(newWindow.getHandle() == originalHandle);

        auto secondResult = RenderWindow::create(config);
        INFO("Second RenderWindow::create error: " << (secondResult.has_value() ? std::string_view{} : std::string_view{secondResult.error()}));
        REQUIRE(secondResult.has_value());
        auto const secondHandle = secondResult->getHandle();
        newWindow = std::move(secondResult).value();
        REQUIRE(newWindow.getHandle() == secondHandle);
        REQUIRE(newWindow.getDisplay() != nullptr);
    }
}

} // namespace morpheus::gfx::x11
