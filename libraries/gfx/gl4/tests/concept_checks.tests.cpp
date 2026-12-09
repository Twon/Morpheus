#include <morpheus/core/base/platform.hpp>
#include <morpheus/gfx/gl4/render_system.hpp>
#include <morpheus/gfx/gl4/traits.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/gfx/platform/concepts/render_window.hpp>

#include <catch2/catch_all.hpp>

namespace morpheus::gfx::gl4
{

TEST_CASE("Test the GL render system adheres to GFX concepts", "[morpheus.gfx.gl4.concept_checks]")
{
    STATIC_REQUIRE(concepts::RenderSystem<RenderSystem<GL4Traits>>);
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS) || (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE) || \
    (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    STATIC_REQUIRE(concepts::RenderWindow<GL4Traits::RenderWindow>);
    STATIC_REQUIRE(concepts::RenderWindow<RenderSystem<GL4Traits>::Window>);
#endif
}

} // namespace morpheus::gfx::gl4
