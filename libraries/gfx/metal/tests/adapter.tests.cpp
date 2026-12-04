#include <morpheus/gfx/metal/adapter.hpp>
#include <morpheus/gfx/platform/concepts/adapter.hpp>
#include <morpheus/gfx/platform/monitor.hpp>

#include <catch2/catch_test_macros.hpp>

namespace morpheus::gfx::metal
{

TEST_CASE("Concept checks and metadata for Metal adapters", "[morpheus.gfx.metal.adapter]")
{
    STATIC_REQUIRE(gfx::concepts::Adapter<Adapter>);
    STATIC_REQUIRE(gfx::concepts::AdapterRange<AdapterList>);

    Adapter const adapter("Mock Metal GPU", 0x42u, true, false, 8ULL * 1024 * 1024 * 1024);
    REQUIRE(adapter.name() == "Mock Metal GPU");
    REQUIRE(adapter.id() == 0x42u);
    REQUIRE(adapter.vendor() == Vendor::Apple);
    REQUIRE(adapter.isLowPower());
    REQUIRE_FALSE(adapter.isRemovable());
    REQUIRE(adapter.memory() == 8ULL * 1024 * 1024 * 1024);

    Monitor const monitor{"Mock Display", 0, 0, 1920, 1080, true};
    [[maybe_unused]] auto const modes = adapter.getVideoModes(monitor);
}

} // namespace morpheus::gfx::metal
