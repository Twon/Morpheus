#pragma once

#include <morpheus/core/base/compiler.hpp>
#include <morpheus/core/conformance/version.hpp>

#include <type_traits>
#include <utility> // IWYU pragma: export

// IntelLLVM (icpx) paired with GCC 14's libstdc++ fails to instantiate std::forward_like
// inside deduced/requires contexts because libstdc++ 14 declares std::forward_like with
// a deduced return type (auto&&). Provide an explicit-return-type C++23 forward_like for
// that combination and delegate to std::forward_like everywhere else.
namespace morpheus::conf
{

// clang-format off
#if defined(__cpp_lib_forward_like) && (__cpp_lib_forward_like >= 202207L) && \
    !((MORPHEUS_IS_INTEL_LLVM_COMPILER) && defined(_GLIBCXX_RELEASE) && (_GLIBCXX_RELEASE == 14))

using std::forward_like;

#else

template <typename T, typename U>
[[nodiscard]] constexpr auto forward_like(U&& x) noexcept
    -> std::conditional_t<
        std::is_rvalue_reference_v<T&&>,
        std::conditional_t<std::is_const_v<std::remove_reference_t<T>>, std::remove_reference_t<U> const&&, std::remove_reference_t<U>&&>,
        std::conditional_t<std::is_const_v<std::remove_reference_t<T>>, std::remove_reference_t<U> const&, std::remove_reference_t<U>&>>
{
    constexpr bool is_adding_const = std::is_const_v<std::remove_reference_t<T>>;
    if constexpr (std::is_lvalue_reference_v<T&&>)
    {
        if constexpr (is_adding_const)
            return std::as_const(x);
        else
            return static_cast<U&>(x);
    }
    else
    {
        if constexpr (is_adding_const)
            return std::move(std::as_const(x));
        else
            return std::move(x);
    }
}

#endif
// clang-format on

} // namespace morpheus::conf
