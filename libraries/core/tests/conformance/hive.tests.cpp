#include "morpheus/core/conformance/hive.hpp"

#include <catch2/catch_test_macros.hpp>

namespace morpheus
{

TEST_CASE("Ensure hiave container is supported and working", "[morpheus.conformance.hive]")
{
    using conf::hv::hive;

    hive<int> container({1, 2, 3});
    REQUIRE(container.size() == 3);
    REQUIRE(container.begin() != container.end());
    REQUIRE(std::distance(container.begin(), container.end()) == 3);

    auto it = container.begin();
    REQUIRE(*it == 1);
    REQUIRE(*(++it) == 2);
    REQUIRE(*(++it) == 3);
}

} // namespace morpheus
