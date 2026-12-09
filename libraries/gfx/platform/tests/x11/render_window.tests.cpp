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

TEST_CASE("Wrap an external X11 window handle without taking ownership", "[morpheus.gfx.x11.render_window.external]")
{
    auto const nullDisplayResult = RenderWindow::create(nullptr, RenderWindow::WindowHandle{1ul});
    REQUIRE_FALSE(nullDisplayResult.has_value());
    REQUIRE_FALSE(nullDisplayResult.error().empty());

    if (std::getenv("DISPLAY") == nullptr)
    {
        return;
    }

    RenderWindow::Config ownerConfig;
    ownerConfig.windowName = "Owned X11 Host Window";
    ownerConfig.width = 320u;
    ownerConfig.height = 240u;
    ownerConfig.visible = false;

    auto ownerResult = RenderWindow::create(ownerConfig);
    INFO("Owner RenderWindow::create error: " << (ownerResult.has_value() ? std::string_view{} : std::string_view{ownerResult.error()}));
    REQUIRE(ownerResult.has_value());
    auto& owner = ownerResult.value();

    auto const zeroHandleResult = RenderWindow::create(owner.getDisplay(), RenderWindow::WindowHandle{});
    REQUIRE_FALSE(zeroHandleResult.has_value());
    REQUIRE_FALSE(zeroHandleResult.error().empty());

    auto const bogusHandleResult = RenderWindow::create(owner.getDisplay(), RenderWindow::WindowHandle{0x7FFFFFFFul});
    REQUIRE_FALSE(bogusHandleResult.has_value());
    REQUIRE_FALSE(bogusHandleResult.error().empty());

    {
        auto wrappedResult = RenderWindow::create(owner.getDisplay(), owner.getHandle());
        INFO("Wrapped RenderWindow::create error: " << (wrappedResult.has_value() ? std::string_view{} : std::string_view{wrappedResult.error()}));
        REQUIRE(wrappedResult.has_value());

        auto& wrapped = wrappedResult.value();
        REQUIRE(wrapped.getDisplay() == owner.getDisplay());
        REQUIRE(wrapped.getHandle() == owner.getHandle());
        REQUIRE(wrapped.name() == ownerConfig.windowName);
        REQUIRE(wrapped.width() == ownerConfig.width);
        REQUIRE(wrapped.height() == ownerConfig.height);
        REQUIRE(wrapped.drawableWidth() == ownerConfig.width);
        REQUIRE(wrapped.drawableHeight() == ownerConfig.height);

        RenderWindow movedWrapped(std::move(wrapped));
        REQUIRE(movedWrapped.getDisplay() == owner.getDisplay());
        REQUIRE(movedWrapped.getHandle() == owner.getHandle());
        REQUIRE(wrapped.getDisplay() == nullptr);
        REQUIRE(wrapped.getHandle() == RenderWindow::WindowHandle{});
    }

    // Destroying the non-owning wrapper must leave the host X11 window and display intact.
    owner.resize();
    REQUIRE(owner.getDisplay() != nullptr);
    REQUIRE(owner.getHandle() != RenderWindow::WindowHandle{});
    REQUIRE(owner.width() == ownerConfig.width);
    REQUIRE(owner.height() == ownerConfig.height);
}

} // namespace morpheus::gfx::x11
