#include "morpheus/core/concurrency/generator.hpp"
#include "morpheus/core/conformance/ranges.hpp"
#include "morpheus/core/conformance/ranges_to.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <list>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace morpheus::conformance
{

namespace
{

concurrency::Generator<std::pair<int, std::string>> generateKeyValues()
{
    co_yield std::pair<int, std::string>{1, "a"};
    co_yield std::pair<int, std::string>{2, "b"};
    co_yield std::pair<int, std::string>{3, "c"};
}

} // namespace

TEST_CASE("Verify ranges_to conformance", "[morpheus.core.conformance.ranges_to]")
{
    GIVEN("An array of integers")
    {
        std::array<int, 4> const input{1, 2, 3, 4};

        WHEN("Materializing via conf::ranges_to::to with explicit container type")
        {
            auto const result = input | conf::ranges::views::transform([](int const v) { return v * 2; }) | conf::ranges_to::to<std::vector<int>>();

            THEN("Expect the converted vector")
            {
                REQUIRE(result == std::vector<int>{2, 4, 6, 8});
            }
        }

        WHEN("Materializing via conf::ranges_to::to with CTAD")
        {
            auto const result = input | conf::ranges_to::to<std::list>();
            STATIC_REQUIRE(std::same_as<std::remove_const_t<decltype(result)>, std::list<int>>);

            THEN("Expect the deduced list")
            {
                REQUIRE(result == std::list<int>{1, 2, 3, 4});
            }
        }
    }

    GIVEN("A nested range of string views")
    {
        std::string_view const text = "morpheus core ranges";

        WHEN("Splitting and converting into a vector of strings")
        {
            auto const words = text | conf::ranges::views::split(' ') | conf::ranges_to::to<std::vector<std::string>>();

            THEN("Expect each split token materialized as std::string")
            {
                REQUIRE(words == std::vector<std::string>{"morpheus", "core", "ranges"});
            }
        }
    }

    GIVEN("A non-common generator yielding key-value pairs")
    {
        WHEN("Materializing into an associative container via conf::ranges_to::to")
        {
            auto const mapped = conf::ranges_to::to<std::map<int, std::string>>(generateKeyValues());

            THEN("Expect all entries inserted without hitting LWG 4121")
            {
                REQUIRE(mapped == std::map<int, std::string>{
                                      {1, "a"},
                                      {2, "b"},
                                      {3, "c"}
                });
            }
        }
    }
}

} // namespace morpheus::conformance
