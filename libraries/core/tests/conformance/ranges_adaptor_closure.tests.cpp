#include "morpheus/core/conformance/ranges.hpp"
#include "morpheus/core/conformance/ranges_adaptor_closure.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <string_view>
#include <vector>

namespace morpheus::conformance
{

namespace
{

struct MultiplySum : conf::ranges_adaptor::range_adaptor_closure<MultiplySum>
{
    int factor = 1;

    template <conf::ranges::input_range R>
    constexpr int operator()(R&& r) const
    {
        int total = 0;
        for (auto const& elem : r)
        {
            total += elem * factor;
        }
        return total;
    }
};

struct SliceView : conf::ranges_adaptor::range_adaptor_closure<SliceView>
{
    std::size_t start = 0;
    std::size_t count = std::string_view::npos;

    constexpr std::string_view operator()(std::string_view const sv) const { return sv.substr(start, count); }
};

struct IncrementAllElements : conf::ranges_adaptor::range_adaptor_closure<IncrementAllElements>
{
    template <conf::ranges::input_range R>
    std::vector<int> operator()(R&& r) const
    {
        std::vector<int> result;
        for (auto const& elem : r)
        {
            result.push_back(elem + 1);
        }
        return result;
    }
};

} // namespace

TEST_CASE("Verify ranges_adaptor_closure conformance", "[morpheus.core.conformance.ranges_adaptor_closure]")
{
    GIVEN("An array of integers")
    {
        std::array<int, 4> const input{1, 2, 3, 4};

        WHEN("Piping directly into a user-defined range adaptor closure")
        {
            auto const result = input | MultiplySum{{}, 3};

            THEN("Expect the closure to be invoked on the range")
            {
                REQUIRE(result == 30);
            }
        }

        WHEN("Piping from a standard view into a user-defined closure")
        {
            auto const result = input | conf::ranges::views::transform([](int const x) { return x * 2; }) | MultiplySum{{}, 2};

            THEN("Expect the composed pipeline to evaluate left to right")
            {
                REQUIRE(result == 40);
            }
        }

        WHEN("Composing two user-defined range adaptor closures")
        {
            auto const pipeline = IncrementAllElements{} | MultiplySum{{}, 2};

            THEN("Expect the composed closure to work with both pipe and call syntax")
            {
                REQUIRE((input | pipeline) == 28);
                REQUIRE(pipeline(input) == 28);
            }
        }

#if MORPHEUS_CPP_LIB_RANGE_ADAPTOR_CLOSURE
        WHEN("Composing a standard range adaptor with a user-defined closure")
        {
            auto const pipeline = conf::ranges::views::transform([](int const x) { return x + 10; }) | MultiplySum{{}, 2};

            THEN("Expect seamless P2387R3 interoperability")
            {
                REQUIRE((input | pipeline) == 100);
            }
        }
#endif
    }

    GIVEN("A compile-time string view")
    {
        WHEN("Applying composed constexpr user-defined closures")
        {
            constexpr auto slice = SliceView{{}, 6, 8} | SliceView{{}, 0, 4};
            constexpr auto result = std::string_view{"Hello Morpheus"} | slice;

            THEN("Expect constexpr evaluation to succeed")
            {
                STATIC_REQUIRE(result == "Morp");
            }
        }
    }
}

} // namespace morpheus::conformance
