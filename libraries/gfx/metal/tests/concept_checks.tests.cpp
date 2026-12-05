#include <morpheus/gfx/metal/render_system.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/gfx/platform/concepts/render_window.hpp>

#include <catch2/catch_all.hpp>

#include <concepts>

namespace morpheus::gfx::metal
{

TEST_CASE("Test the Metal render system adheres to GFX concepts", "[morpheus.gfx.metal.concept_checks]")
{
    STATIC_REQUIRE(concepts::RenderSystem<RenderSystem>);
    STATIC_REQUIRE(concepts::RenderWindow<RenderSystem::Window>);
    STATIC_REQUIRE(concepts::RenderWindow<RenderSystem::RenderWindow>);
    STATIC_REQUIRE(std::same_as<RenderSystem::Window, macos::RenderWindow>);
    STATIC_REQUIRE(std::same_as<RenderSystem::RenderWindow, macos::RenderWindow>);
}

} // namespace morpheus::gfx::metal
