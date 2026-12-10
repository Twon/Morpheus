#include <morpheus/gfx/d3d12/render_system.hpp>
#include <morpheus/gfx/d3d12/render_window.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/gfx/platform/concepts/render_window.hpp>

#include <catch2/catch_all.hpp>

#include <concepts>
#include <type_traits>

namespace morpheus::gfx::d3d12
{

TEST_CASE("Test the D3D12 render system adheres to GFX concepts", "[morpheus.gfx.d3d12.concept_checks]")
{
    STATIC_REQUIRE(concepts::RenderSystem<RenderSystem>);
    STATIC_REQUIRE(concepts::RenderWindow<RenderWindow>);
    STATIC_REQUIRE(concepts::RenderWindow<RenderSystem::Window>);
    STATIC_REQUIRE(concepts::RenderWindow<RenderSystem::RenderWindow>);
    STATIC_REQUIRE(std::same_as<RenderSystem::Window, RenderWindow>);
    STATIC_REQUIRE(std::same_as<RenderSystem::RenderWindow, RenderWindow>);

    STATIC_REQUIRE_FALSE(std::copy_constructible<RenderSystem>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<RenderSystem>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<RenderSystem>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<RenderSystem>);
    STATIC_REQUIRE(std::is_nothrow_destructible_v<RenderSystem>);

    STATIC_REQUIRE_FALSE(std::copy_constructible<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_destructible_v<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_convertible_v<RenderWindow&&, RenderWindow>);
}

} // namespace morpheus::gfx::d3d12
