#include <morpheus/core/base/noinline.hpp>
#include <morpheus/core/conformance/stacktrace.hpp>
#include <morpheus/core/conversion/adapters/std/stacktrace.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string>

namespace morpheus
{

namespace
{

struct NoinlineMemberTest
{
    int value = 10;

    MORPHEUS_FUNCTION_NOINLINE int add(int delta)
    {
        value += delta;
        return value;
    }

    MORPHEUS_FUNCTION_NOINLINE int get() const
    {
        return value;
    }

    MORPHEUS_FUNCTION_NOINLINE static int multiply(int a, int b)
    {
        return a * b;
    }
};

template <typename T>
MORPHEUS_FUNCTION_NOINLINE T noinline_template_add(T a, T b)
{
    return a + b;
}

} // namespace

MORPHEUS_FUNCTION_NOINLINE int morpheus_test_noinline_free_function(int x)
{
    return x + 1;
}

MORPHEUS_FUNCTION_NOINLINE inline int morpheus_test_noinline_inline_function(int x)
{
    return x * 2;
}

MORPHEUS_FUNCTION_NOINLINE conf::st::stacktrace morpheus_test_noinline_stacktrace_inner()
{
    return MORPHEUS_CURRENT_STACKTRACE;
}

MORPHEUS_FUNCTION_NOINLINE conf::st::stacktrace morpheus_test_noinline_stacktrace_outer()
{
    auto st = morpheus_test_noinline_stacktrace_inner();
    [[maybe_unused]] volatile int prevent_tail_call = 1;
    return st;
}

TEST_CASE("MORPHEUS_FUNCTION_NOINLINE can be applied to free, inline, template, and member functions", "[morpheus.base.noinline]")
{
    REQUIRE(morpheus_test_noinline_free_function(41) == 42);
    REQUIRE(morpheus_test_noinline_inline_function(21) == 42);
    REQUIRE(noinline_template_add(20, 22) == 42);

    NoinlineMemberTest obj{};
    REQUIRE(obj.add(5) == 15);
    REQUIRE(obj.get() == 15);
    REQUIRE(NoinlineMemberTest::multiply(6, 7) == 42);
}

TEST_CASE("MORPHEUS_FUNCTION_NOINLINE preserves stack frames in stacktrace", "[morpheus.base.noinline]")
{
    auto const direct_st = MORPHEUS_CURRENT_STACKTRACE;
    auto const nested_st = morpheus_test_noinline_stacktrace_outer();

    INFO("Direct stacktrace:\n" << to_string(direct_st));
    INFO("Nested stacktrace:\n" << to_string(nested_st));
    REQUIRE(nested_st.size() == direct_st.size() + 2);
}

} // namespace morpheus
