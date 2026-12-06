#include "morpheus/gfx/platform/concepts/render_window.hpp"
#include "morpheus/gfx/platform/win32/render_window.hpp"

#include <catch2/catch_test_macros.hpp>

#include <type_traits>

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

} // namespace morpheus::gfx::win32
