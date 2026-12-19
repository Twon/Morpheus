#include "morpheus/core/base/compiler.hpp"
#include "morpheus/core/base/noinline.hpp"
#include "morpheus/core/concurrency/generator.hpp"
#include "morpheus/core/conformance/coro.hpp"
#include "morpheus/core/conformance/ranges.hpp"

#include <catch2/catch_test_macros.hpp>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>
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

namespace
{

/// A minimal allocator that records every allocation and deallocation it performs. Memory is obtained through a
/// rebound std::allocator so the counting allocator can be used to drive a generator's coroutine frame via the
/// std::generator-style std::allocator_arg protocol. The aggregate counts are shared (by pointer) across rebinds so
/// that the std::byte rebound used for the frame and the original instance observe the same tallies.
template <typename T = std::byte>
class CountingAllocator
{
public:
    using value_type = T;

    explicit CountingAllocator(std::vector<std::size_t>& allocations, std::vector<std::size_t>& deallocations) noexcept
        : allocations_(&allocations)
        , deallocations_(&deallocations)
    {}

    template <typename U>
    CountingAllocator(CountingAllocator<U> const& other) noexcept
        : allocations_(other.allocations_)
        , deallocations_(other.deallocations_)
    {}

    [[nodiscard]] T* allocate(std::size_t n)
    {
        allocations_->push_back(n * sizeof(T));
        return std::allocator<T>{}.allocate(n);
    }

    void deallocate(T* p, std::size_t n)
    {
        deallocations_->push_back(n * sizeof(T));
        std::allocator<T>{}.deallocate(p, n);
    }

    template <typename U>
    bool operator==(CountingAllocator<U> const& rhs) const noexcept
    {
        return allocations_ == rhs.allocations_ && deallocations_ == rhs.deallocations_;
    }

    template <typename U>
    bool operator!=(CountingAllocator<U> const& rhs) const noexcept
    {
        return !(*this == rhs);
    }

    std::vector<std::size_t>* allocations_;
    std::vector<std::size_t>* deallocations_;
};

} // namespace

namespace
{

/// Marked noinline to prevent Heap Allocation eLision Optimization (HALO) in optimized Release builds: when a
/// coroutine is inlined and its lifetime does not escape the caller's scope, the compiler may elide
/// `operator new`/`operator delete` and place the frame on the stack, bypassing the allocator under test.
MORPHEUS_FUNCTION_NOINLINE
Generator<int, CountingAllocator<>> preventHalo(Generator<int, CountingAllocator<>> generator) noexcept
{
    return generator;
}

} // namespace

#if (MORPHEUS_COMPILER == MORPHEUS_GNUC_COMPILER)
// GCC < 15 emits a false-positive -Wmismatched-new-delete when a coroutine promise's operator new
// accepts std::allocator_arg_t and extra arguments while operator delete takes (void*, std::size_t)
// (GCC Bug 109224).
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif // (MORPHEUS_COMPILER == MORPHEUS_GNUC_COMPILER)

TEST_CASE("Generator allocates the coroutine frame with the supplied allocator", "[morpheus.concurrency.generator.allocator]")
{
    std::vector<std::size_t> allocations;
    std::vector<std::size_t> deallocations;
    CountingAllocator alloc{allocations, deallocations};

    auto const makeGenerator = [](std::allocator_arg_t, CountingAllocator<>) -> Generator<int, CountingAllocator<>>
    {
        for (int i = 0; i < 5; ++i)
        {
            co_yield i;
        }
    };
    auto generator = preventHalo(makeGenerator(std::allocator_arg, alloc));

    REQUIRE(allocations.size() == 1);
    REQUIRE(deallocations.empty());

    auto const expectedRange = conf::ranges::views::iota(0, 5);
    REQUIRE(conf::ranges::equal(generator, expectedRange));

    // Producing all of the values must not allocate or deallocate any further frames.
    REQUIRE(allocations.size() == 1);
    REQUIRE(deallocations.empty());
}

TEST_CASE("Generator deallocates the coroutine frame exactly once with the supplied allocator", "[morpheus.concurrency.generator.allocator]")
{
    std::vector<std::size_t> allocations;
    std::vector<std::size_t> deallocations;
    CountingAllocator alloc{allocations, deallocations};

    {
        auto const makeGenerator = [](std::allocator_arg_t, CountingAllocator<>) -> Generator<int, CountingAllocator<>>
        {
            for (int i = 0; i < 5; ++i)
            {
                co_yield i;
            }
        };
        auto generator = preventHalo(makeGenerator(std::allocator_arg, alloc));

        auto const expectedRange = conf::ranges::views::iota(0, 5);
        REQUIRE(conf::ranges::equal(generator, expectedRange));

        REQUIRE(allocations.size() == 1);
        REQUIRE(deallocations.empty());
    }

    // Destroying the generator must release the single coroutine frame through the same allocator.
    REQUIRE(allocations.size() == 1);
    REQUIRE(deallocations.size() == 1);
    // The deallocation must be exactly the same total size that was allocated.
    REQUIRE(deallocations.front() == allocations.front());
}

namespace
{

/// Marked noinline to prevent Heap Allocation eLision Optimization (HALO) in optimized Release builds: when an
/// uniterated coroutine is inlined and its lifetime does not escape the caller's scope, the compiler may elide
/// `operator new`/`operator delete` and place the frame on the stack, bypassing the allocator under test.
MORPHEUS_FUNCTION_NOINLINE Generator<int, CountingAllocator<>> emptyAllocatorGenerator(std::allocator_arg_t, CountingAllocator<>)
{
    co_return;
}

} // namespace

TEST_CASE("Allocator is used even for an empty generator that is never iterated", "[morpheus.concurrency.generator.allocator]")
{
    std::vector<std::size_t> allocations;
    std::vector<std::size_t> deallocations;
    CountingAllocator alloc{allocations, deallocations};

    {
        [[maybe_unused]] auto generator = emptyAllocatorGenerator(std::allocator_arg, alloc);

        // The coroutine frame is allocated eagerly when the coroutine is created, regardless of iteration.
        REQUIRE(allocations.size() == 1);
        REQUIRE(deallocations.empty());
    }

    REQUIRE(allocations.size() == 1);
    REQUIRE(deallocations.size() == 1);
}

namespace
{

MORPHEUS_FUNCTION_NOINLINE
Generator<int, CountingAllocator<>> freeAllocatorGenerator(std::allocator_arg_t, CountingAllocator<>, int start, int stop)
{
    for (int i = start; i < stop; ++i)
    {
        co_yield i;
    }
}

struct MemberAllocatorGenerator
{
    MORPHEUS_FUNCTION_NOINLINE
    Generator<int, CountingAllocator<>> generate(std::allocator_arg_t, CountingAllocator<>, int count) const
    {
        for (int i = 0; i < count; ++i)
        {
            co_yield i;
        }
    }
};

} // namespace

TEST_CASE("Allocator works with free function, member function, and capturing lambda coroutines", "[morpheus.concurrency.generator.allocator]")
{
    std::vector<std::size_t> allocations;
    std::vector<std::size_t> deallocations;
    CountingAllocator alloc{allocations, deallocations};

    SECTION("Free function with trailing arguments")
    {
        {
            auto generator = freeAllocatorGenerator(std::allocator_arg, alloc, 2, 6);
            REQUIRE(conf::ranges::equal(generator, conf::ranges::views::iota(2, 6)));
        }
        REQUIRE(allocations.size() == 1);
        REQUIRE(deallocations.size() == 1);
        REQUIRE(deallocations.front() == allocations.front());
    }

    SECTION("Non-static member function with trailing arguments")
    {
        {
            MemberAllocatorGenerator const host;
            auto generator = host.generate(std::allocator_arg, alloc, 4);
            REQUIRE(conf::ranges::equal(generator, conf::ranges::views::iota(0, 4)));
        }
        REQUIRE(allocations.size() == 1);
        REQUIRE(deallocations.size() == 1);
        REQUIRE(deallocations.front() == allocations.front());
    }

    SECTION("Capturing lambda")
    {
        {
            int count = 3;
            auto const makeGenerator = [count](std::allocator_arg_t, CountingAllocator<>) -> Generator<int, CountingAllocator<>>
            {
                for (int i = 0; i < count; ++i)
                {
                    co_yield i;
                }
            };
            auto generator = preventHalo(makeGenerator(std::allocator_arg, alloc));
            REQUIRE(conf::ranges::equal(generator, conf::ranges::views::iota(0, 3)));
        }
        REQUIRE(allocations.size() == 1);
        REQUIRE(deallocations.size() == 1);
        REQUIRE(deallocations.front() == allocations.front());
    }
}

TEST_CASE("Default-constructible custom allocator works without std::allocator_arg", "[morpheus.concurrency.generator.allocator]")
{
    auto generator = [](int count) -> Generator<int, std::allocator<std::byte>>
    {
        for (int i = 0; i < count; ++i)
        {
            co_yield i;
        }
    }(4);

    REQUIRE(conf::ranges::equal(generator, conf::ranges::views::iota(0, 4)));
}

TEST_CASE("Allocator-aware generator aligns storage on unaligned pmr buffer", "[morpheus.concurrency.generator.allocator]")
{
    alignas(std::max_align_t) std::byte buffer[4096]{};
    std::pmr::monotonic_buffer_resource pool(buffer + 1, sizeof(buffer) - 1, std::pmr::null_memory_resource());
    std::pmr::polymorphic_allocator<std::byte> alloc(&pool);

    auto generator =
        [](std::allocator_arg_t, std::pmr::polymorphic_allocator<std::byte>, int count) -> Generator<int, std::pmr::polymorphic_allocator<std::byte>>
    {
        for (int i = 0; i < count; ++i)
        {
            co_yield i;
        }
    }(std::allocator_arg, alloc, 5);

    REQUIRE(conf::ranges::equal(generator, conf::ranges::views::iota(0, 5)));
}

TEST_CASE("Move-assigning a generator destroys its previous coroutine frame via the allocator", "[morpheus.concurrency.generator.allocator]")
{
    std::vector<std::size_t> allocations;
    std::vector<std::size_t> deallocations;
    CountingAllocator alloc{allocations, deallocations};

    {
        auto first = freeAllocatorGenerator(std::allocator_arg, alloc, 0, 2);
        auto second = freeAllocatorGenerator(std::allocator_arg, alloc, 10, 13);

        REQUIRE(allocations.size() == 2);
        REQUIRE(deallocations.empty());

        first = std::move(second);
        REQUIRE(deallocations.size() == 1);
        REQUIRE(deallocations.front() == allocations.front());

        auto& self = first;
        first = std::move(self);
        REQUIRE(deallocations.size() == 1);

        REQUIRE(conf::ranges::equal(first, conf::ranges::views::iota(10, 13)));
    }

    REQUIRE(allocations.size() == 2);
    REQUIRE(deallocations.size() == 2);
}

#if (MORPHEUS_COMPILER == MORPHEUS_GNUC_COMPILER)
    #pragma GCC diagnostic pop
#endif // (MORPHEUS_COMPILER == MORPHEUS_GNUC_COMPILER)

} // namespace morpheus::concurrency
