#include "morpheus/core/concurrency/generator.hpp"
#include "morpheus/core/conformance/coro.hpp"
#include "morpheus/core/conformance/ranges.hpp"

#include <catch2/catch_test_macros.hpp>

#include <concepts>
#include <cstddef>
#include <type_traits>
#include <utility>
#include <vector>

namespace morpheus::concurrency
{

TEST_CASE("Test a iterator traits hold true for generator iterators", "[morpheus.concurrency.generator.iterator_traits]")
{
    STATIC_REQUIRE(std::is_same_v<std::iterator_traits<Generator<int>::iterator>::difference_type, std::ptrdiff_t>);
    STATIC_REQUIRE(std::is_same_v<std::iterator_traits<Generator<int>::iterator>::value_type, int>);
    STATIC_REQUIRE(std::is_same_v<std::iterator_traits<Generator<int>::iterator>::pointer, int const*>);
    STATIC_REQUIRE(std::is_same_v<std::iterator_traits<Generator<int>::iterator>::reference, int const&>);
    STATIC_REQUIRE(std::is_same_v<std::iterator_traits<Generator<int>::iterator>::iterator_category, std::input_iterator_tag>);
}

TEST_CASE("Ensure generator iterators meet required concepts", "[morpheus.concurrency.generator.concepts]")
{
    STATIC_REQUIRE(std::indirectly_readable<Generator<int>::iterator>);

    STATIC_REQUIRE(std::weakly_incrementable<Generator<int>::iterator>);
    STATIC_REQUIRE(std::semiregular<Generator<int>::iterator>);
    STATIC_REQUIRE(conf::ranges::range<Generator<int>>);
}

TEST_CASE("Test a simple integrer based coroutine", "[morpheus.concurrency.generator]")
{
    auto generateSequence = [](int start = 0, int stop = 5, int step = 1) noexcept -> Generator<int>
    {
        for (int i = start; i < stop; i += step)
        {
            co_yield i;
        }
    };

    auto const expectedRange = conf::ranges::views::iota(0, 5) | conf::ranges::views::transform([](auto x) { return x * 5; });
    REQUIRE(conf::ranges::equal(generateSequence(0, 25, 5), expectedRange));
}

TEST_CASE("Ensure generator supports explicit co_return", "[morpheus.concurrency.generator]")
{
    STATIC_REQUIRE(std::is_void_v<decltype(std::declval<Generator<int>::promise_type&>().return_void())>);

    SECTION("Immediate co_return produces an empty sequence")
    {
        auto emptyGenerator = []() noexcept -> Generator<int> { co_return; };

        auto const gen = emptyGenerator();
        REQUIRE(gen.begin() == gen.end());
    }

    SECTION("Early co_return stops yielding remaining elements")
    {
        auto earlyStopGenerator = [](int const limit) noexcept -> Generator<int>
        {
            for (int i = 0; i < 10; ++i)
            {
                if (i == limit)
                {
                    co_return;
                }
                co_yield i;
            }
        };

        std::vector<int> values;
        for (int const value : earlyStopGenerator(3))
        {
            values.push_back(value);
        }
        REQUIRE(values == std::vector<int>{0, 1, 2});
    }
}

} // namespace morpheus::concurrency
