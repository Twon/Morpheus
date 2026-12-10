#include <morpheus/gfx/d3d12/render_system.hpp>

#include <catch2/catch_all.hpp>

#include <string>
#include <utility>

namespace morpheus::gfx::d3d12::test
{

TEST_CASE("Verify the Graphics API", "[morpheus.gfx.d3d12.render_system.api]")
{
    STATIC_REQUIRE(RenderSystem::getGraphicsApi() == "Direct X 12");
    STATIC_REQUIRE(!RenderSystem::getGraphicsApiDescription().empty());
}

TEST_CASE("Create D3D12 RenderSystem and validate lifecycle", "[morpheus.gfx.d3d12.render_system]")
{
    SECTION("Empty adapter is rejected cleanly")
    {
        Adapter const emptyAdapter;
        auto result = RenderSystem::create(emptyAdapter);
        REQUIRE_FALSE(result.has_value());
        REQUIRE_FALSE(result.error().empty());
    }

    SECTION("Creates D3D12 RenderSystem with active factory, device, and command queue")
    {
        auto renderSystemResult = RenderSystem::create();
        INFO("RenderSystem::create() error: " << (renderSystemResult ? std::string{} : renderSystemResult.error()));
        REQUIRE(renderSystemResult.has_value());

        RenderSystem renderSystem(std::move(renderSystemResult).value());
        REQUIRE(renderSystem.factory() != nullptr);
        REQUIRE(renderSystem.device() != nullptr);
        REQUIRE(renderSystem.commandQueue() != nullptr);

        // Move construction transfers COM resources and leaves moved-from system inert
        RenderSystem moved(std::move(renderSystem));
        REQUIRE(moved.factory() != nullptr);
        REQUIRE(moved.device() != nullptr);
        REQUIRE(moved.commandQueue() != nullptr);
        REQUIRE(renderSystem.factory() == nullptr);
        REQUIRE(renderSystem.device() == nullptr);
        REQUIRE(renderSystem.commandQueue() == nullptr);

        RenderWindow::Config hiddenConfig;
        hiddenConfig.windowName = "D3D12 Moved System Window";
        hiddenConfig.width = 240u;
        hiddenConfig.height = 160u;
        hiddenConfig.visible = false;
        auto movedWindowResult = renderSystem.createWindow(hiddenConfig);
        REQUIRE_FALSE(movedWindowResult.has_value());
        REQUIRE_FALSE(movedWindowResult.error().empty());

        // Self-move-assignment preserves active handles
        auto& selfRef = moved;
        moved = std::move(selfRef);
        REQUIRE(moved.factory() != nullptr);
        REQUIRE(moved.device() != nullptr);
        REQUIRE(moved.commandQueue() != nullptr);

        // Move-assignment replaces resources cleanly
        auto replacementResult = RenderSystem::create();
        REQUIRE(replacementResult.has_value());
        moved = std::move(replacementResult).value();
        REQUIRE(moved.factory() != nullptr);
        REQUIRE(moved.device() != nullptr);
        REQUIRE(moved.commandQueue() != nullptr);
    }

    SECTION("Creates D3D12 RenderSystem from an enumerated adapter when available")
    {
        for (auto const& adapter : RenderSystem::enumerateAdapters())
        {
            auto renderSystemResult = RenderSystem::create(adapter);
            INFO("RenderSystem::create(adapter) error: " << (renderSystemResult ? std::string{} : renderSystemResult.error()));
            REQUIRE(renderSystemResult.has_value());
            REQUIRE(renderSystemResult->factory() != nullptr);
            REQUIRE(renderSystemResult->device() != nullptr);
            REQUIRE(renderSystemResult->commandQueue() != nullptr);
            break;
        }
    }
}

} // namespace morpheus::gfx::d3d12::test
