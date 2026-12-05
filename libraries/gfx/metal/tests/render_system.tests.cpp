#include <morpheus/gfx/metal/render_system.hpp>

#include <catch2/catch_all.hpp>

#include <utility>

namespace morpheus::gfx::metal
{

TEST_CASE("Verify the Graphics API", "[morpheus.gfx.metal.render_system.api]")
{
    STATIC_REQUIRE(RenderSystem::getGraphicsApi() == "Metal");
    STATIC_REQUIRE(!RenderSystem::getGraphicsApiDescription().empty());
}

TEST_CASE("Metal RenderSystem uses the common macOS platform RenderWindow", "[morpheus.gfx.metal.render_system.window]")
{
    RenderSystem::Window::Config config;
    config.windowName = "Metal Platform Window";
    config.width = 320u;
    config.height = 200u;
    config.visible = false;
    config.fullScreen = false;

    auto windowResult = RenderSystem::Window::create(config);
    REQUIRE(windowResult);

    auto window = std::move(windowResult).value();
    REQUIRE(window.getHandle() != nullptr);
    REQUIRE(window.getViewHandle() != nullptr);
    REQUIRE(window.getMetalLayer() == nullptr);

    auto layerResult = RenderSystem::attachMetalLayer(window);
    REQUIRE(layerResult);
    REQUIRE(layerResult.value() != nullptr);
    REQUIRE(window.getMetalLayer() == layerResult.value());

    // Subsequent attach calls reuse the same CAMetalLayer
    auto layerAgain = RenderSystem::attachMetalLayer(window);
    REQUIRE(layerAgain);
    REQUIRE(layerAgain.value() == layerResult.value());

    // Moved-from window fails cleanly
    RenderSystem::Window moved{std::move(window)};
    REQUIRE(moved.getMetalLayer() == layerResult.value());
    REQUIRE_FALSE(RenderSystem::attachMetalLayer(window));
}

} // namespace morpheus::gfx::metal
