#include <morpheus/gfx/platform/concepts/adapter.hpp>
#include <morpheus/gfx/platform/concepts/video_mode.hpp>
#include <morpheus/gfx/vulkan/adapter.hpp>
#include <morpheus/gfx/vulkan/video_mode.hpp>

#include <catch2/catch_test_macros.hpp>

namespace morpheus::gfx::vulkan
{

TEST_CASE("Concept checks for vulkan adapters", "[morpheus.gfx.vulkan.adapter.concepts]")
{
    STATIC_REQUIRE(gfx::concepts::VideoMode<VideoMode>);
    STATIC_REQUIRE(gfx::concepts::Adapter<Adapter>);
    STATIC_REQUIRE(gfx::concepts::AdapterRange<AdapterList>);
}

TEST_CASE("Vulkan adapter stores self-contained device metadata", "[morpheus.gfx.vulkan.adapters]")
{
    boost::uuids::uuid const uuid{
        {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16}
    };
    Adapter const adapter(
        "Mock Vulkan GPU", 0x1234u, Vendor::Apple, vk::PhysicalDeviceType::eDiscreteGpu, 8ULL * 1024 * 1024 * 1024, uuid, VK_MAKE_API_VERSION(0, 1, 3, 0), 42u);

    REQUIRE(adapter.name() == "Mock Vulkan GPU");
    REQUIRE(adapter.id() == 0x1234u);
    REQUIRE(adapter.vendor() == Vendor::Apple);
    REQUIRE(adapter.deviceType() == vk::PhysicalDeviceType::eDiscreteGpu);
    REQUIRE(adapter.isDiscrete());
    REQUIRE_FALSE(adapter.isIntegrated());
    REQUIRE(adapter.memory() == 8ULL * 1024 * 1024 * 1024);
    REQUIRE(adapter.deviceUuid() == uuid);
    REQUIRE(adapter.apiVersion() == VK_MAKE_API_VERSION(0, 1, 3, 0));
    REQUIRE(adapter.driverVersion() == 42u);
    REQUIRE(adapter == adapter);
    Monitor const mockMonitor{"Mock Display", 0, 0, 1920, 1080, true};
    [[maybe_unused]] auto const modes = adapter.getVideoModes(mockMonitor);

    Adapter const integrated(
        "Integrated GPU", 0x5678u, Vendor::Intel, vk::PhysicalDeviceType::eIntegratedGpu, 2ULL * 1024 * 1024 * 1024, boost::uuids::uuid{}, 0u, 1u);
    REQUIRE(integrated.isIntegrated());
    REQUIRE_FALSE(integrated.isDiscrete());
    REQUIRE(adapter != integrated);
}

TEST_CASE("Enumerate Vulkan adapters without creating a RenderSystem", "[morpheus.gfx.vulkan.adapters]")
{
    auto const adapters = enumerateAdapters();
    for (auto const& adapter : adapters)
    {
        // LCOV_EXCL_START
        // Headless CI runners do not have a Vulkan ICD installed.
        REQUIRE_FALSE(adapter.name().empty());
        Monitor const mockMonitor{"Mock Display", 0, 0, 1920, 1080, true};
        auto const modes = adapter.getVideoModes(mockMonitor);
        (void)modes;
        // LCOV_EXCL_STOP
    }
}

} // namespace morpheus::gfx::vulkan
