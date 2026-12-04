#pragma once

#include <morpheus/core/conformance/ranges.hpp>

#include <concepts>
#include <functional>
#include <type_traits>
#include <utility>

namespace morpheus::containers::ranges
{

namespace detail
{

struct RangeAdaptorClosureBase
{};

} // namespace detail

/// \class RangeAdaptorClosure
///     CRTP base class enabling pipe syntax (`range | closure` and `closure1 | closure2`) for user-defined
///     range adaptor closure objects, implementing P2387R3 [range.adaptor.object].
/// \tparam Derived The cv-unqualified object type deriving from this base class.
template <typename Derived>
requires std::is_object_v<Derived> && std::same_as<Derived, std::remove_cv_t<Derived>>
class RangeAdaptorClosure : public detail::RangeAdaptorClosureBase
{};

namespace detail
{

template <typename T, typename U>
requires(!std::same_as<T, RangeAdaptorClosure<U>>)
void derivedFromRangeAdaptorClosure(RangeAdaptorClosure<U> const&);

/// \concept IsRangeAdaptorClosure
///     Checks whether \p T is a non-range type publicly and unambiguously deriving from a single
///     specialization of `RangeAdaptorClosure` (and is not itself a `RangeAdaptorClosure` specialization).
template <typename T>
concept IsRangeAdaptorClosure =
    !conf::ranges::range<std::remove_cvref_t<T>> && requires(std::remove_cvref_t<T> const& t) { derivedFromRangeAdaptorClosure<std::remove_cvref_t<T>>(t); };

/// \class ComposedClosure
///     Range adaptor closure object representing the left-to-right composition `lhs | rhs`.
template <typename Lhs, typename Rhs>
class ComposedClosure : public RangeAdaptorClosure<ComposedClosure<Lhs, Rhs>>
{
public:
    template <typename L, typename R>
    requires std::constructible_from<Lhs, L> && std::constructible_from<Rhs, R>
    constexpr ComposedClosure(std::in_place_t, L&& lhs, R&& rhs)
        : mLhs(std::forward<L>(lhs))
        , mRhs(std::forward<R>(rhs))
    {}

    template <conf::ranges::range Range>
    requires std::invocable<Lhs&, Range> && std::invocable<Rhs&, std::invoke_result_t<Lhs&, Range>>
    [[nodiscard]] constexpr decltype(auto) operator()(Range&& r) &
    {
        return std::invoke(mRhs, std::invoke(mLhs, std::forward<Range>(r)));
    }

    template <conf::ranges::range Range>
    requires std::invocable<Lhs const&, Range> && std::invocable<Rhs const&, std::invoke_result_t<Lhs const&, Range>>
    [[nodiscard]] constexpr decltype(auto) operator()(Range&& r) const&
    {
        return std::invoke(mRhs, std::invoke(mLhs, std::forward<Range>(r)));
    }

    template <conf::ranges::range Range>
    requires std::invocable<Lhs&&, Range> && std::invocable<Rhs&&, std::invoke_result_t<Lhs&&, Range>>
    [[nodiscard]] constexpr decltype(auto) operator()(Range&& r) &&
    {
        return std::invoke(std::move(mRhs), std::invoke(std::move(mLhs), std::forward<Range>(r)));
    }

    template <conf::ranges::range Range>
    requires std::invocable<Lhs const&&, Range> && std::invocable<Rhs const&&, std::invoke_result_t<Lhs const&&, Range>>
    [[nodiscard]] constexpr decltype(auto) operator()(Range&& r) const&&
    {
        return std::invoke(std::move(mRhs), std::invoke(std::move(mLhs), std::forward<Range>(r)));
    }

private:
    Lhs mLhs;
    Rhs mRhs;
};

template <conf::ranges::range R, typename Closure>
requires IsRangeAdaptorClosure<Closure> && std::invocable<Closure, R>
[[nodiscard]] constexpr decltype(auto) operator|(R&& r, Closure&& closure)
{
    return std::invoke(std::forward<Closure>(closure), std::forward<R>(r));
}

template <typename Lhs, typename Rhs>
requires IsRangeAdaptorClosure<Lhs> && IsRangeAdaptorClosure<Rhs> && std::constructible_from<std::decay_t<Lhs>, Lhs> &&
         std::constructible_from<std::decay_t<Rhs>, Rhs>
[[nodiscard]] constexpr auto operator|(Lhs&& lhs, Rhs&& rhs)
{
    return ComposedClosure<std::decay_t<Lhs>, std::decay_t<Rhs>>(std::in_place, std::forward<Lhs>(lhs), std::forward<Rhs>(rhs));
}

} // namespace detail

} // namespace morpheus::containers::ranges
