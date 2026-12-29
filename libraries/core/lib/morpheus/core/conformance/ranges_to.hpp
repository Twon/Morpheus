#pragma once

#include <morpheus/core/base/compiler.hpp>
#include <morpheus/core/conformance/version.hpp>

#if __has_include(<ranges>)
    #include <ranges> // IWYU pragma: export
#endif

// GCC 14's libstdc++ implementation of std::ranges::to suffers from LWG 4121
// (https://cplusplus.github.io/LWG/issue4121), which breaks converting non-common input ranges
// (such as generators) into associative containers, and also triggers a deduced return type error
// in std::forward_like when compiled with Clang/IntelLLVM against libstdc++ 14. Route GCC 14 and
// libstdc++ 14 through the Morpheus fallback implementation until GCC/libstdc++ 15+.
// clang-format off
#if defined(__cpp_lib_ranges_to_container) && (__cpp_lib_ranges_to_container >= 202202L) && \
    !((MORPHEUS_COMPILER == MORPHEUS_GNUC_COMPILER) && (MORPHEUS_COMP_VER >= 140000000) && (MORPHEUS_COMP_VER < 150000000)) && \
    !(defined(_GLIBCXX_RELEASE) && (_GLIBCXX_RELEASE == 14))
    namespace morpheus::conf { namespace ranges_to = ::std::ranges; }
#else
    #include <morpheus/core/containers/ranges/to.hpp> // IWYU pragma: export
    namespace morpheus::conf { namespace ranges_to = ::morpheus::containers::ranges; }
#endif
// clang-format on
