#include "morpheus/core/conformance/ranges.hpp"
#include "morpheus/core/containers/ranges/adaptor_closure.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace morpheus::containers::ranges
{

namespace
{

template <typename Lhs, typename Rhs>
concept Pipeable = requires(Lhs&& lhs, Rhs&& rhs) { std::forward<Lhs>(lhs) | std::forward<Rhs>(rhs); };

struct SumClosure : RangeAdaptorClosure<SumClosure>
{
    template <conf::ranges::input_range R>
    constexpr int operator()(R&& r) const
    {
        int total = 0;
        for (auto const& elem : r)
        {
            total += elem;
        }
        return total;
    }
};

struct ScaleClosure : RangeAdaptorClosure<ScaleClosure>
{
    int factor = 1;

    template <conf::ranges::input_range R>
    std::vector<int> operator()(R&& r) const
    {
        std::vector<int> result;
        for (auto const& elem : r)
        {
            result.push_back(elem * factor);
        }
        return result;
    }
};

struct OffsetClosure : RangeAdaptorClosure<OffsetClosure>
{
    int delta = 0;

    template <conf::ranges::input_range R>
    std::vector<int> operator()(R&& r) const
    {
        std::vector<int> result;
        for (auto const& elem : r)
        {
            result.push_back(elem + delta);
        }
        return result;
    }
};

struct SliceClosure : RangeAdaptorClosure<SliceClosure>
{
    std::size_t start = 0;
    std::size_t count = std::string_view::npos;

    constexpr std::string_view operator()(std::string_view const sv) const { return sv.substr(start, count); }
};

enum class ValueCategory
{
    LValue,
    ConstLValue,
    RValue,
    ConstRValue
};

struct CategoryRecordingClosure : RangeAdaptorClosure<CategoryRecordingClosure>
{
    template <conf::ranges::range R>
    std::pair<ValueCategory, std::vector<int>> operator()(R&& r) &
    {
        return {ValueCategory::LValue, std::vector<int>(conf::ranges::begin(r), conf::ranges::end(r))};
    }

    template <conf::ranges::range R>
    std::pair<ValueCategory, std::vector<int>> operator()(R&& r) const&
    {
        return {ValueCategory::ConstLValue, std::vector<int>(conf::ranges::begin(r), conf::ranges::end(r))};
    }

    template <conf::ranges::range R>
    std::pair<ValueCategory, std::vector<int>> operator()(R&& r) &&
    {
        return {ValueCategory::RValue, std::vector<int>(conf::ranges::begin(r), conf::ranges::end(r))};
    }

    template <conf::ranges::range R>
    std::pair<ValueCategory, std::vector<int>> operator()(R&& r) const&&
    {
        return {ValueCategory::ConstRValue, std::vector<int>(conf::ranges::begin(r), conf::ranges::end(r))};
    }
};

struct IdentityRangeClosure : RangeAdaptorClosure<IdentityRangeClosure>
{
    ValueCategory invokedAs = ValueCategory::LValue;

    template <conf::ranges::range R>
    std::vector<int> operator()(R&& r) &
    {
        invokedAs = ValueCategory::LValue;
        return std::vector<int>(conf::ranges::begin(r), conf::ranges::end(r));
    }

    template <conf::ranges::range R>
    std::vector<int> operator()(R&& r) const&
    {
        return std::vector<int>(conf::ranges::begin(r), conf::ranges::end(r));
    }

    template <conf::ranges::range R>
    std::vector<int> operator()(R&& r) &&
    {
        invokedAs = ValueCategory::RValue;
        return std::vector<int>(conf::ranges::begin(r), conf::ranges::end(r));
    }

    template <conf::ranges::range R>
    std::vector<int> operator()(R&& r) const&&
    {
        return std::vector<int>(conf::ranges::begin(r), conf::ranges::end(r));
    }
};

struct MoveOnlyClosure : RangeAdaptorClosure<MoveOnlyClosure>
{
    std::unique_ptr<int> multiplier;

    explicit MoveOnlyClosure(int const m)
        : multiplier(std::make_unique<int>(m))
    {}

    template <conf::ranges::input_range R>
    std::vector<int> operator()(R&& r) &&
    {
        std::vector<int> result;
        int const m = *multiplier;
        for (auto const& elem : r)
        {
            result.push_back(elem * m);
        }
        return result;
    }
};

struct PrivateClosure : private RangeAdaptorClosure<PrivateClosure>
{
    template <conf::ranges::range R>
    int operator()(R&&) const
    {
        return 0;
    }
};

struct RangeAndClosure : RangeAdaptorClosure<RangeAndClosure>
{
    std::array<int, 2> data{1, 2};

    auto begin() const { return data.begin(); }
    auto end() const { return data.end(); }

    template <conf::ranges::range R>
    int operator()(R&&) const
    {
        return 0;
    }
};

struct AmbiguousClosure
    : ScaleClosure
    , OffsetClosure
{
    template <conf::ranges::range R>
    int operator()(R&&) const
    {
        return 0;
    }
};

struct DerivedClosure : SumClosure
{};

} // namespace

TEST_CASE("RangeAdaptorClosure supports piping ranges and views", "[morpheus.core.containers.ranges.adaptor_closure]")
{
    std::array<int, 4> const input{1, 2, 3, 4};

    SECTION("Direct pipe and function-call syntax")
    {
        constexpr SumClosure sum{};
        REQUIRE((input | sum) == 10);
        REQUIRE(sum(input) == 10);
    }

    SECTION("Aggregate closure with member initializers")
    {
        constexpr std::string_view text = "Hello Morpheus";
        REQUIRE((text | SliceClosure{{}, 6, 8}) == "Morpheus");
    }

    SECTION("Piping from standard range views without ADL ambiguity")
    {
        auto const total = conf::ranges::views::iota(1, 5) | conf::ranges::views::transform([](int const x) { return x * 2; }) | SumClosure{};
        REQUIRE(total == 20);
    }

    SECTION("Subclasses inheriting from an existing closure remain valid closures")
    {
        REQUIRE((input | DerivedClosure{}) == 10);
    }
}

TEST_CASE("RangeAdaptorClosure supports closure composition and value categories", "[morpheus.core.containers.ranges.adaptor_closure.compose]")
{
    std::array<int, 3> const input{1, 2, 3};

    SECTION("Associative left-to-right composition")
    {
        auto const pipeline = ScaleClosure{{}, 2} | OffsetClosure{{}, 1} | SumClosure{};
        REQUIRE((input | pipeline) == 15);
        REQUIRE(pipeline(input) == 15);
        REQUIRE(((input | ScaleClosure{{}, 2}) | OffsetClosure{{}, 1} | SumClosure{}) == 15);
    }

    SECTION("Value category preservation on single and composed closures")
    {
        CategoryRecordingClosure single{};
        REQUIRE((input | single).first == ValueCategory::LValue);

        auto const& constSingle = single;
        REQUIRE((input | constSingle).first == ValueCategory::ConstLValue);

        REQUIRE((input | std::move(single)).first == ValueCategory::RValue);

        auto const constSingle2 = CategoryRecordingClosure{};
        REQUIRE((input | std::move(constSingle2)).first == ValueCategory::ConstRValue);

        auto composed = IdentityRangeClosure{} | CategoryRecordingClosure{};
        auto const lvalueResult = input | composed;
        REQUIRE(lvalueResult.first == ValueCategory::LValue);
        REQUIRE(lvalueResult.second == std::vector<int>{1, 2, 3});

        auto const& constComposed = composed;
        REQUIRE((input | constComposed).first == ValueCategory::ConstLValue);

        REQUIRE((input | std::move(composed)).first == ValueCategory::RValue);

        auto const constComposed2 = IdentityRangeClosure{} | CategoryRecordingClosure{};
        REQUIRE((input | std::move(constComposed2)).first == ValueCategory::ConstRValue);
    }

    SECTION("Move-only closures work as rvalues and reject lvalue composition")
    {
        STATIC_REQUIRE_FALSE(Pipeable<MoveOnlyClosure&, SumClosure>);
        STATIC_REQUIRE(Pipeable<MoveOnlyClosure&&, SumClosure>);

        auto const singleResult = input | MoveOnlyClosure(3);
        REQUIRE(singleResult == std::vector<int>{3, 6, 9});

        auto composedMoveOnly = MoveOnlyClosure(3) | SumClosure{};
        REQUIRE((input | std::move(composedMoveOnly)) == 18);
    }
}

TEST_CASE("RangeAdaptorClosure enforces P2387R3 concept constraints", "[morpheus.core.containers.ranges.adaptor_closure.constraints]")
{
    STATIC_REQUIRE(Pipeable<std::array<int, 3> const&, SumClosure>);
    STATIC_REQUIRE(Pipeable<ScaleClosure, SumClosure>);
    STATIC_REQUIRE(Pipeable<std::array<int, 3> const&, DerivedClosure>);

    // Types violating P2387R3 requirements must not participate in operator|.
    STATIC_REQUIRE_FALSE(Pipeable<std::array<int, 3> const&, PrivateClosure>);
    STATIC_REQUIRE_FALSE(Pipeable<std::array<int, 3> const&, RangeAndClosure>);
    STATIC_REQUIRE_FALSE(Pipeable<std::array<int, 3> const&, AmbiguousClosure>);
    STATIC_REQUIRE_FALSE(Pipeable<std::array<int, 3> const&, RangeAdaptorClosure<SumClosure>>);
    // RangeAndClosure is a range (not a closure), so it pipes as a range into SumClosure, not as a closure on the RHS.
    STATIC_REQUIRE(Pipeable<RangeAndClosure, SumClosure>);
    STATIC_REQUIRE_FALSE(Pipeable<SumClosure, RangeAndClosure>);
    STATIC_REQUIRE_FALSE(Pipeable<PrivateClosure, SumClosure>);
    STATIC_REQUIRE_FALSE(Pipeable<AmbiguousClosure, SumClosure>);
    STATIC_REQUIRE_FALSE(Pipeable<int, SumClosure>);
}

TEST_CASE("RangeAdaptorClosure supports constexpr evaluation", "[morpheus.core.containers.ranges.adaptor_closure.constexpr]")
{
    constexpr auto directSlice = std::string_view{"Hello Morpheus"} | SliceClosure{{}, 6, 8};
    STATIC_REQUIRE(directSlice == "Morpheus");

    constexpr auto composedSlice = SliceClosure{{}, 6, 8} | SliceClosure{{}, 0, 4};
    constexpr auto result = std::string_view{"Hello Morpheus"} | composedSlice;
    STATIC_REQUIRE(result == "Morp");

    constexpr std::array<int, 4> arr{1, 2, 3, 4};
    STATIC_REQUIRE((arr | SumClosure{}) == 10);
}

} // namespace morpheus::containers::ranges
