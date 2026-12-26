#pragma once

#include <morpheus/core/base/compiler.hpp>
#include <morpheus/core/conformance/version.hpp>

#if __has_include(<ranges>)
    #include <ranges> // IWYU pragma: export
#endif

// P2387R3 (std::ranges::range_adaptor_closure) was added in libc++ 19 and libstdc++ 14,
// even though earlier releases already defined __cpp_lib_ranges >= 202202L for other papers.
// IntelLLVM (icpx) paired with libstdc++ 14 fails to instantiate _Pipe's std::forward_like,
// so route IntelLLVM + libstdc++ 14 through the Morpheus fallback until libstdc++ 15+.
// clang-format off
#if defined(__cpp_lib_ranges) && (__cpp_lib_ranges >= 202202L) && (!defined(_LIBCPP_VERSION) || (_LIBCPP_VERSION >= 190000)) && \
    (!defined(_GLIBCXX_RELEASE) || (_GLIBCXX_RELEASE >= 14)) && \
    !((MORPHEUS_IS_INTEL_LLVM_COMPILER) && defined(_GLIBCXX_RELEASE) && (_GLIBCXX_RELEASE == 14))
    #define MORPHEUS_CPP_LIB_RANGE_ADAPTOR_CLOSURE 1
    namespace morpheus::conf::ranges_adaptor
    {
        using ::std::ranges::range_adaptor_closure;
    }
#else
    #define MORPHEUS_CPP_LIB_RANGE_ADAPTOR_CLOSURE 0
    #include <morpheus/core/containers/ranges/adaptor_closure.hpp> // IWYU pragma: export
    namespace morpheus::conf::ranges_adaptor
    {
        template <typename Derived>
        using range_adaptor_closure = ::morpheus::containers::ranges::RangeAdaptorClosure<Derived>;
    }
#endif
// clang-format on
