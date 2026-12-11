#include <morpheus/core/base/platform.hpp>
#include <morpheus/gfx/gl4/render_system.hpp>
#include <morpheus/gfx/gl4/traits.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <utility>

namespace morpheus::gfx::gl4::test
{

TEST_CASE("Verify the Graphics API", "[morpheus.gfx.gl4.render_system.api]")
{
    STATIC_REQUIRE(RenderSystem<GL4Traits>::getGraphicsApi() == "Open GL 4");
    STATIC_REQUIRE(!RenderSystem<GL4Traits>::getGraphicsApiDescription().empty());
}

TEST_CASE("Test the GL render system", "[morpheus.gfx.gl4.render_system]")
{
    auto renderSystemResult = RenderSystem<GL4Traits>::create();
    REQUIRE(renderSystemResult.has_value());

    RenderSystem<GL4Traits> const renderSystem(std::move(renderSystemResult).value());

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    char const* const displayEnv = std::getenv("DISPLAY");
    if (displayEnv == nullptr || displayEnv[0] == '\0')
    {
        return; // LCOV_EXCL_LINE
    }
#endif

    RenderSystem<GL4Traits>::Window::Config config;
    config.windowName = "GL4 RenderSystem Window";
    config.width = 240u;
    config.height = 160u;
    config.colourDepth = 32u;
    config.visible = false;
    config.fullScreen = false;

    auto windowResult = renderSystem.createWindow(config);
    REQUIRE(windowResult.has_value());
    REQUIRE(windowResult->name() == "GL4 RenderSystem Window");
    REQUIRE(windowResult->width() == 240u);
    REQUIRE(windowResult->height() == 160u);
}

} // namespace morpheus::gfx::gl4::test
