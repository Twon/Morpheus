#pragma once

#include <morpheus/core/conformance/ranges.hpp>
#include <morpheus/core/conformance/version.hpp>

#include <concepts>
#include <cstddef>
#include <functional>
#include <iterator>
#include <tuple>
#include <type_traits>
#include <utility>

namespace morpheus::containers::ranges
{

namespace detail
{

template <typename...>
inline constexpr bool alwaysFalse = false;

/// \concept ReservableContainer
///     Exposition-only concept `reservable-container` from [range.utility.conv.general].
template <typename Container>
concept ReservableContainer = conf::ranges::sized_range<Container> && requires(Container& c, conf::ranges::range_size_t<Container> n) {
    c.reserve(n);
    { c.capacity() } -> std::same_as<decltype(n)>;
    { c.max_size() } -> std::same_as<decltype(n)>;
};

/// \concept Cpp17InputIterator
///     Checks whether an iterator satisfies the legacy Cpp17InputIterator category requirement
///     used by [range.utility.conv.to]/(2.1.3).
template <typename Iter>
concept Cpp17InputIterator = requires { typename std::iterator_traits<Iter>::iterator_category; } &&
                             std::derived_from<typename std::iterator_traits<Iter>::iterator_category, std::input_iterator_tag>;

/// \concept ContainerAppendable
///     Exposition-only concept `container-appendable` from [range.utility.conv.general]
///     (incorporating LWG 4016 and LWG 4121 to avoid invalid `c.emplace(c.end(), ...)` on associative containers).
template <typename Container, typename Ref>
concept ContainerAppendable = requires(Container& c, Ref&& ref) {
    requires(
        requires { c.emplace_back(std::forward<Ref>(ref)); } || requires { c.push_back(std::forward<Ref>(ref)); } ||
        requires { c.emplace_hint(c.end(), std::forward<Ref>(ref)); } || requires { c.insert(c.end(), std::forward<Ref>(ref)); });
};

/// \brief Appends or inserts a single element into a container following the priority order of [range.utility.conv.general]
///        with LWG 4016 and LWG 4121 applied.
template <typename Container, typename Ref>
requires ContainerAppendable<Container, Ref>
constexpr void appendElement(Container& c, Ref&& ref)
{
    if constexpr (requires { c.emplace_back(std::forward<Ref>(ref)); })
    {
        c.emplace_back(std::forward<Ref>(ref));
    }
    else if constexpr (requires { c.push_back(std::forward<Ref>(ref)); })
    {
        c.push_back(std::forward<Ref>(ref));
    }
    else if constexpr (requires { c.emplace_hint(c.end(), std::forward<Ref>(ref)); })
    {
        c.emplace_hint(c.end(), std::forward<Ref>(ref));
    }
    else
    {
        c.insert(c.end(), std::forward<Ref>(ref));
    }
}

/// \struct PhonyInputIterator
///     Exposition-only `input-iterator` type from [range.utility.conv.to]/3 used solely in unevaluated
///     CTAD expressions to deduce container template arguments from an input range.
template <conf::ranges::input_range R>
struct PhonyInputIterator
{
    using iterator_category = std::input_iterator_tag;
    using value_type = conf::ranges::range_value_t<R>;
    using difference_type = std::ptrdiff_t;
    using pointer = std::add_pointer_t<conf::ranges::range_reference_t<R>>;
    using reference = conf::ranges::range_reference_t<R>;

    reference operator*() const;                      // not defined
    pointer operator->() const;                       // not defined
    PhonyInputIterator& operator++();                 // not defined
    PhonyInputIterator operator++(int);               // not defined
    bool operator==(PhonyInputIterator const&) const; // not defined
};

template <template <typename...> class C, typename R, typename... Args>
concept DeducibleFromRange = requires { C(std::declval<R>(), std::declval<Args>()...); };

#if (defined(__cpp_lib_ranges_to_container) && (__cpp_lib_ranges_to_container >= 202202L)) || \
    (defined(__cpp_lib_containers_ranges) && (__cpp_lib_containers_ranges >= 202202L))
template <template <typename...> class C, typename R, typename... Args>
concept DeducibleFromRangeTag = requires { C(std::from_range, std::declval<R>(), std::declval<Args>()...); };
#endif

template <template <typename...> class C, typename R, typename... Args>
concept DeducibleFromIterators = requires { C(std::declval<PhonyInputIterator<R>>(), std::declval<PhonyInputIterator<R>>(), std::declval<Args>()...); };

template <template <typename...> class C, typename R, typename... Args>
concept DeducibleContainer = DeducibleFromRange<C, R, Args...>
#if (defined(__cpp_lib_ranges_to_container) && (__cpp_lib_ranges_to_container >= 202202L)) || \
    (defined(__cpp_lib_containers_ranges) && (__cpp_lib_containers_ranges >= 202202L))
                             || DeducibleFromRangeTag<C, R, Args...>
#endif
                             || DeducibleFromIterators<C, R, Args...>;

template <template <typename...> class C, typename R, typename... Args>
struct DeduceContainer;

template <template <typename...> class C, typename R, typename... Args>
requires DeducibleFromRange<C, R, Args...>
struct DeduceContainer<C, R, Args...>
{
    using type = decltype(C(std::declval<R>(), std::declval<Args>()...));
};

#if (defined(__cpp_lib_ranges_to_container) && (__cpp_lib_ranges_to_container >= 202202L)) || \
    (defined(__cpp_lib_containers_ranges) && (__cpp_lib_containers_ranges >= 202202L))
template <template <typename...> class C, typename R, typename... Args>
requires(!DeducibleFromRange<C, R, Args...>) && DeducibleFromRangeTag<C, R, Args...>
struct DeduceContainer<C, R, Args...>
{
    using type = decltype(C(std::from_range, std::declval<R>(), std::declval<Args>()...));
};
#endif

template <template <typename...> class C, typename R, typename... Args>
requires(!DeducibleFromRange<C, R, Args...>) &&
#if (defined(__cpp_lib_ranges_to_container) && (__cpp_lib_ranges_to_container >= 202202L)) || \
    (defined(__cpp_lib_containers_ranges) && (__cpp_lib_containers_ranges >= 202202L))
        (!DeducibleFromRangeTag<C, R, Args...>) &&
#endif
        DeducibleFromIterators<C, R, Args...>
struct DeduceContainer<C, R, Args...>
{
    using type = decltype(C(std::declval<PhonyInputIterator<R>>(), std::declval<PhonyInputIterator<R>>(), std::declval<Args>()...));
};

template <template <typename...> class C, typename R, typename... Args>
using DeducedContainer = DeduceContainer<C, R, Args...>::type;

template <typename C, typename R>
concept CompatibleElementRange = conf::ranges::input_range<C> && std::convertible_to<conf::ranges::range_reference_t<R>, conf::ranges::range_value_t<C>>;

template <typename C, typename R>
concept DirectlyConvertibleTarget = (!conf::ranges::input_range<C>) || CompatibleElementRange<C, R>;

} // namespace detail

/// \brief Converts an input range to a non-view container of explicit type \p C, implementing P1206R7 [range.utility.conv.to].
/// \tparam C Target cv-unqualified non-view class type.
/// \tparam R Source input range type.
/// \tparam Args Additional constructor argument types forwarded to \p C.
/// \param r Source range to materialize into \p C.
/// \param args Additional arguments forwarded when constructing \p C.
/// \return A newly constructed object of type \p C populated from \p r.
template <typename C, conf::ranges::input_range R, typename... Args>
requires(!conf::ranges::view<C>)
[[nodiscard]] constexpr C to(R&& r, Args&&... args)
{
    static_assert(!std::is_const_v<C> && !std::is_volatile_v<C> && std::is_class_v<C>, "Target type C for ranges::to must be a cv-unqualified class type.");

    if constexpr (detail::DirectlyConvertibleTarget<C, R>)
    {
        if constexpr (std::constructible_from<C, R, Args...>)
        {
            return C(std::forward<R>(r), std::forward<Args>(args)...);
        }
#if (defined(__cpp_lib_ranges_to_container) && (__cpp_lib_ranges_to_container >= 202202L)) || \
    (defined(__cpp_lib_containers_ranges) && (__cpp_lib_containers_ranges >= 202202L))
        else if constexpr (std::constructible_from<C, std::from_range_t, R, Args...>)
        {
            return C(std::from_range, std::forward<R>(r), std::forward<Args>(args)...);
        }
#endif
        else if constexpr (conf::ranges::common_range<R> && detail::Cpp17InputIterator<conf::ranges::iterator_t<R>> &&
                           std::constructible_from<C, conf::ranges::iterator_t<R>, conf::ranges::sentinel_t<R>, Args...>)
        {
            return C(conf::ranges::begin(r), conf::ranges::end(r), std::forward<Args>(args)...);
        }
        else if constexpr (std::constructible_from<C, Args...> && detail::ContainerAppendable<C, conf::ranges::range_reference_t<R>>)
        {
            C c(std::forward<Args>(args)...);
            if constexpr (conf::ranges::sized_range<R> && detail::ReservableContainer<C>)
            {
                c.reserve(static_cast<conf::ranges::range_size_t<C>>(conf::ranges::size(r)));
            }
            auto it = conf::ranges::begin(r);
            auto const sent = conf::ranges::end(r);
            for (; it != sent; ++it)
            {
                detail::appendElement(c, *it);
            }
            return c;
        }
        else
        {
            static_assert(detail::alwaysFalse<C, R, Args...>, "ranges::to cannot construct target container C from range R and Args...");
        }
    }
    else if constexpr (conf::ranges::input_range<conf::ranges::range_reference_t<R>>)
    {
        // LWG 3984: wrap lvalue r with ref_view so non-viewable or move-only ranges work recursively.
        return morpheus::containers::ranges::to<C>(
            conf::ranges::views::transform(conf::ranges::ref_view(r),
                                           [](auto&& elem) -> conf::ranges::range_value_t<C>
                                           { return morpheus::containers::ranges::to<conf::ranges::range_value_t<C>>(std::forward<decltype(elem)>(elem)); }),
            std::forward<Args>(args)...);
    }
    else
    {
        static_assert(detail::alwaysFalse<C, R, Args...>, "ranges::to cannot convert elements of range R to target container C.");
    }
}

/// \brief Converts an input range to a container deduced via CTAD from class template \p C, implementing P1206R7 [range.utility.conv.to].
/// \tparam C Target container class template whose arguments are deduced from \p R and \p Args.
/// \tparam R Source input range type.
/// \tparam Args Additional constructor argument types forwarded to the deduced container.
/// \param r Source range to materialize into the deduced specialization of \p C.
/// \param args Additional arguments forwarded when deducing and constructing \p C.
/// \return A newly constructed specialization of \p C populated from \p r.
template <template <typename...> class C, conf::ranges::input_range R, typename... Args>
requires detail::DeducibleContainer<C, R, Args...>
[[nodiscard]] constexpr auto to(R&& r, Args&&... args) -> detail::DeducedContainer<C, R, Args...>
{
    return morpheus::containers::ranges::to<detail::DeducedContainer<C, R, Args...>>(std::forward<R>(r), std::forward<Args>(args)...);
}

namespace detail
{

// P2387R3 (std::ranges::range_adaptor_closure) was added in libc++ 19 and libstdc++ 14,
// even though earlier releases already defined __cpp_lib_ranges >= 202202L for other papers.
#if defined(__cpp_lib_ranges) && (__cpp_lib_ranges >= 202202L) && (!defined(_LIBCPP_VERSION) || (_LIBCPP_VERSION >= 190000)) && \
    (!defined(_GLIBCXX_RELEASE) || (_GLIBCXX_RELEASE >= 14))

template <typename Derived>
using RangeAdaptorClosure = conf::ranges::range_adaptor_closure<Derived>;

#else

struct RangeAdaptorClosureBase
{};

template <typename T>
concept IsRangeAdaptorClosure = std::derived_from<std::remove_cvref_t<T>, RangeAdaptorClosureBase> && !conf::ranges::range<std::remove_cvref_t<T>>;

template <typename Derived>
class RangeAdaptorClosure : public RangeAdaptorClosureBase
{
    friend Derived;

    constexpr RangeAdaptorClosure() = default;
};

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

#endif // P2387R3 std::ranges::range_adaptor_closure

/// \class ToClosure
///     Range adaptor closure object returned by `to<C>(args...)` for an explicit target type \p C.
template <typename C, typename... BoundArgs>
class ToClosure : public RangeAdaptorClosure<ToClosure<C, BoundArgs...>>
{
public:
    template <typename... Args>
    requires(sizeof...(Args) == sizeof...(BoundArgs)) && (std::constructible_from<BoundArgs, Args> && ...)
    constexpr explicit ToClosure(std::in_place_t, Args&&... args)
        : mArgs(std::forward<Args>(args)...)
    {}

    template <conf::ranges::input_range R>
    [[nodiscard]] constexpr C operator()(R&& r) &
    {
        return invokeImpl(std::forward<R>(r), mArgs, std::index_sequence_for<BoundArgs...>{});
    }

    template <conf::ranges::input_range R>
    [[nodiscard]] constexpr C operator()(R&& r) const&
    {
        return invokeImpl(std::forward<R>(r), mArgs, std::index_sequence_for<BoundArgs...>{});
    }

    template <conf::ranges::input_range R>
    [[nodiscard]] constexpr C operator()(R&& r) &&
    {
        return invokeImpl(std::forward<R>(r), std::move(mArgs), std::index_sequence_for<BoundArgs...>{});
    }

    template <conf::ranges::input_range R>
    [[nodiscard]] constexpr C operator()(R&& r) const&&
    {
        return invokeImpl(std::forward<R>(r), std::move(mArgs), std::index_sequence_for<BoundArgs...>{});
    }

private:
    template <typename R, typename Tuple, std::size_t... Is>
    static constexpr C invokeImpl(R&& r, Tuple&& args, std::index_sequence<Is...>)
    {
        return morpheus::containers::ranges::to<C>(std::forward<R>(r), std::get<Is>(std::forward<Tuple>(args))...);
    }

    std::tuple<BoundArgs...> mArgs;
};

/// \class ToDeducedClosure
///     Range adaptor closure object returned by `to<C>(args...)` for a class template \p C deduced via CTAD.
template <template <typename...> class C, typename... BoundArgs>
class ToDeducedClosure : public RangeAdaptorClosure<ToDeducedClosure<C, BoundArgs...>>
{
public:
    template <typename... Args>
    requires(sizeof...(Args) == sizeof...(BoundArgs)) && (std::constructible_from<BoundArgs, Args> && ...)
    constexpr explicit ToDeducedClosure(std::in_place_t, Args&&... args)
        : mArgs(std::forward<Args>(args)...)
    {}

    template <conf::ranges::input_range R>
    requires DeducibleContainer<C, R, BoundArgs&...>
    [[nodiscard]] constexpr auto operator()(R&& r) & -> DeducedContainer<C, R, BoundArgs&...>
    {
        return invokeImpl(std::forward<R>(r), mArgs, std::index_sequence_for<BoundArgs...>{});
    }

    template <conf::ranges::input_range R>
    requires DeducibleContainer<C, R, BoundArgs const&...>
    [[nodiscard]] constexpr auto operator()(R&& r) const& -> DeducedContainer<C, R, BoundArgs const&...>
    {
        return invokeImpl(std::forward<R>(r), mArgs, std::index_sequence_for<BoundArgs...>{});
    }

    template <conf::ranges::input_range R>
    requires DeducibleContainer<C, R, BoundArgs&&...>
    [[nodiscard]] constexpr auto operator()(R&& r) && -> DeducedContainer<C, R, BoundArgs&&...>
    {
        return invokeImpl(std::forward<R>(r), std::move(mArgs), std::index_sequence_for<BoundArgs...>{});
    }

    template <conf::ranges::input_range R>
    requires DeducibleContainer<C, R, BoundArgs const&&...>
    [[nodiscard]] constexpr auto operator()(R&& r) const&& -> DeducedContainer<C, R, BoundArgs const&&...>
    {
        return invokeImpl(std::forward<R>(r), std::move(mArgs), std::index_sequence_for<BoundArgs...>{});
    }

private:
    template <typename R, typename Tuple, std::size_t... Is>
    static constexpr auto invokeImpl(R&& r, Tuple&& args, std::index_sequence<Is...>)
    {
        return morpheus::containers::ranges::to<C>(std::forward<R>(r), std::get<Is>(std::forward<Tuple>(args))...);
    }

    std::tuple<BoundArgs...> mArgs;
};

} // namespace detail

/// \brief Creates a range adaptor closure object that converts a piped range into container \p C, implementing P1206R7 [range.utility.conv.adaptors].
/// \tparam C Target cv-unqualified non-view class type.
/// \tparam Args Additional constructor argument types captured by value and forwarded when constructing \p C.
/// \param args Additional constructor arguments bound into the returned closure.
/// \return A range adaptor closure object supporting pipe syntax (`range | to<C>(args...)`).
template <typename C, typename... Args>
requires(!conf::ranges::view<C>) && (std::constructible_from<std::decay_t<Args>, Args> && ...)
[[nodiscard]] constexpr auto to(Args&&... args)
{
    static_assert(!std::is_const_v<C> && !std::is_volatile_v<C> && std::is_class_v<C>, "Target type C for ranges::to must be a cv-unqualified class type.");
    return detail::ToClosure<C, std::decay_t<Args>...>(std::in_place, std::forward<Args>(args)...);
}

/// \brief Creates a range adaptor closure object that converts a piped range into a CTAD-deduced specialization of \p C, implementing P1206R7
/// [range.utility.conv.adaptors].
/// \tparam C Target container class template whose arguments are deduced when invoked with a range.
/// \tparam Args Additional constructor argument types captured by value and forwarded when deducing and constructing \p C.
/// \param args Additional constructor arguments bound into the returned closure.
/// \return A range adaptor closure object supporting pipe syntax (`range | to<C>(args...)`).
template <template <typename...> class C, typename... Args>
requires(std::constructible_from<std::decay_t<Args>, Args> && ...)
[[nodiscard]] constexpr auto to(Args&&... args)
{
    return detail::ToDeducedClosure<C, std::decay_t<Args>...>(std::in_place, std::forward<Args>(args)...);
}

} // namespace morpheus::containers::ranges
