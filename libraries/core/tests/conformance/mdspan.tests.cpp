#include <morpheus/core/conformance/mdspan.hpp>

#include <catch2/catch_test_macros.hpp>

#include <vector>

namespace morpheus
{

TEST_CASE("conf::mdspan works multi-dimensional views", "[morpheus.conformance.mdspan]")
{
    std::vector v{1, 2, 3, 4, 5, 6, 7, 8, 9};
    conf::md::mdspan mdspan(v.data(), 3, 3);

    REQUIRE(mdspan[0, 0] == 1);
    REQUIRE(mdspan[0, 1] == 2);
    REQUIRE(mdspan[0, 2] == 3);
    REQUIRE(mdspan[1, 0] == 4);
    REQUIRE(mdspan[1, 1] == 5);
    REQUIRE(mdspan[1, 2] == 6);
    REQUIRE(mdspan[2, 0] == 7);
    REQUIRE(mdspan[2, 1] == 8);
    REQUIRE(mdspan[2, 2] == 9);
}

} // namespace morpheus
