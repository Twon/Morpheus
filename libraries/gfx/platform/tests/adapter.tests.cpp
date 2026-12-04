#include "morpheus/gfx/platform/adapter.hpp"
#include "morpheus/gfx/platform/concepts/adapter.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>

namespace morpheus::gfx
{

TEST_CASE("Ensure platform adapters construct and expose metadata", "[morpheus.gfx.adapter]")
{
    STATIC_REQUIRE(concepts::Adapter<Adapter<std::uint32_t>>);

    SECTION("Default constructor")
    {
        Adapter<std::uint32_t> const adapter;
        REQUIRE(adapter.id() == 0u);
        REQUIRE(adapter.name().empty());
        REQUIRE(adapter.vendor() == Vendor::Unknown);
    }

    SECTION("Parameterized constructor, comparison, and video mode query")
    {
        Adapter<std::uint32_t> const adapter(0x10DEu, "Mock GPU", Vendor::NVidia);
        Adapter<std::uint32_t> const other(0x1002u, "Other GPU", Vendor::AmdAti);

        REQUIRE(adapter.id() == 0x10DEu);
        REQUIRE(adapter.name() == "Mock GPU");
        REQUIRE(adapter.vendor() == Vendor::NVidia);
        REQUIRE(adapter == adapter);
        REQUIRE(adapter != other);

        Monitor const monitor{"Test Display", 0, 0, 1920, 1080, true};
        [[maybe_unused]] auto const modes = adapter.getVideoModes(monitor);
    }
}

} // namespace morpheus::gfx
