#include "morpheus/gfx/platform/concepts/render_window.hpp"
#include "morpheus/gfx/platform/x11/render_window.hpp"

#include <catch2/catch_test_macros.hpp>

#include <type_traits>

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

    RenderWindow::Config const config;
    [[maybe_unused]] auto const result = RenderWindow::create(config).and_then(
        // LCOV_EXCL_START
        [&config](auto&& window) -> conf::exp::expected<RenderWindow, std::string>
        {
            // The window will not get created on CI as they have no monitors attached so code coverage is disabled.
            REQUIRE(!window.fullScreen());
            REQUIRE(window.width() == config.width);
            REQUIRE(window.height() == config.height);
            REQUIRE(window.colourDepth() == config.colourDepth);

            RenderWindow newWindow(std::move(window));
            REQUIRE(!newWindow.fullScreen());
            REQUIRE(newWindow.width() == config.width);
            REQUIRE(newWindow.height() == config.height);
            REQUIRE(newWindow.colourDepth() == config.colourDepth);
            return conf::exp::expected<RenderWindow, std::string>{std::move(newWindow)};
        }
        // LCOV_EXCL_STOP
    );
}

TEST_CASE("Ensure default construction of a x11 render window by defaulted config accessors", "[morpheus.gfx.x11.render_window]")
{
    /*
        RenderWindow::Config const config;
        RenderWindow window(config);

        REQUIRE(!window.fullScreen());
        REQUIRE(window.width() == config.width);
        REQUIRE(window.height() == config.height);
        REQUIRE(window.colourDepth() == config.colourDepth);
        REQUIRE(IsWindowVisible(window.getHandle()));

        RECT rect;
        REQUIRE(GetClientRect(window.getHandle(), &rect));
        REQUIRE(window.width() == static_cast<std::int16_t>(rect.right - rect.left));
        REQUIRE(window.height() == static_cast<std::int16_t>(rect.bottom - rect.top));
    */
}

} // namespace morpheus::gfx::x11
