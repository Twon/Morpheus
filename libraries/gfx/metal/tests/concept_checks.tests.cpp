#include <morpheus/gfx/metal/render_system.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/gfx/platform/concepts/render_window.hpp>

#include <catch2/catch_all.hpp>

#include <concepts>
#include <type_traits>

namespace morpheus::gfx::metal
{

TEST_CASE("Test the Metal render system adheres to GFX concepts", "[morpheus.gfx.metal.concept_checks]")
{
    STATIC_REQUIRE(concepts::RenderSystem<RenderSystem>);
    STATIC_REQUIRE(concepts::RenderWindow<RenderWindow>);
    STATIC_REQUIRE(concepts::RenderWindow<RenderSystem::Window>);
    STATIC_REQUIRE(concepts::RenderWindow<RenderSystem::RenderWindow>);
    STATIC_REQUIRE(std::same_as<RenderSystem::Window, RenderWindow>);
    STATIC_REQUIRE(std::same_as<RenderSystem::RenderWindow, RenderWindow>);

    STATIC_REQUIRE_FALSE(std::copy_constructible<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_convertible_v<RenderWindow&&, RenderWindow>);
}

} // namespace morpheus::gfx::metal
