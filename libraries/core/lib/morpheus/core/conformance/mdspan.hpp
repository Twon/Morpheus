#pragma once

// clang-format off
#if __has_include(<mdspan>)
    #include <mdspan> // IWYU pragma: export
    namespace morpheus::conf { namespace md = ::std; }
#else
    #include <mdspan/mdspan.hpp> // IWYU pragma: export
    namespace morpheus::conf { namespace md = ::std; }
#endif
// clang-format on
