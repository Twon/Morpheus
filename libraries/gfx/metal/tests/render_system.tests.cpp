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

TEST_CASE("Metal RenderSystem creates an encapsulated RenderWindow backed by the common macOS window", "[morpheus.gfx.metal.render_system.window]")
{
    auto createdSystem = RenderSystem::create();
    REQUIRE(createdSystem.has_value());

    RenderSystem const renderSystem(std::move(createdSystem).value());

    RenderWindow::Config config;
    config.windowName = "Metal Platform Window";
    config.width = 320u;
    config.height = 200u;
    config.colourDepth = 32u;
    config.visible = false;
    config.fullScreen = false;

    REQUIRE_FALSE(renderSystem.attachWindow(static_cast<RenderWindow::WindowHandle>(nullptr)));
    REQUIRE_FALSE(RenderWindow::attach(static_cast<RenderWindow::WindowHandle>(nullptr)));

    if (RenderSystem::enumerateAdapters().empty())
    {
        REQUIRE_FALSE(renderSystem.createWindow(config));
        SKIP("No Metal device available"); // LCOV_EXCL_LINE
    }

    auto windowResult = renderSystem.createWindow(config);
    REQUIRE(windowResult);

    RenderWindow window(std::move(windowResult).value());
    auto const originalHandle = window.getHandle();
    REQUIRE(originalHandle != nullptr);
    REQUIRE(window.name() == "Metal Platform Window");
    REQUIRE(window.width() == 320u);
    REQUIRE(window.height() == 200u);
    REQUIRE(window.colourDepth() == 32u);
    REQUIRE_FALSE(window.fullScreen());
    REQUIRE_FALSE(window.visible());
    REQUIRE(window.backingScaleFactor() >= 1.0);
    REQUIRE(window.drawableWidth() >= window.width());
    REQUIRE(window.drawableHeight() >= window.height());

    window.resize();

    RenderWindow moved{std::move(window)};
    REQUIRE(moved.getHandle() == originalHandle);
    REQUIRE(window.getHandle() == nullptr);

    window.close();
    moved.close();
    REQUIRE(moved.getHandle() == nullptr);
    moved.close();
    REQUIRE(moved.getHandle() == nullptr);

    RenderWindow::Config badMonitorConfig = config;
    badMonitorConfig.monitor = Monitor{"MissingMetalDisplay", 0, 0, 800, 600, false};
    REQUIRE_FALSE(renderSystem.createWindow(badMonitorConfig));
    REQUIRE(renderSystem.createWindow({}).has_value());
}

} // namespace morpheus::gfx::metal
