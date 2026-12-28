#pragma once

// clang-format off
#if __has_include(<mdspan>)
    #include <mdspan> // IWYU pragma: export
    namespace morpheus::conf { namespace md = ::std; }
#else
    #include <experimental/mdspan.hpp> // IWYU pragma: export
    namespace morpheus::conf { namespace md = ::experimental; }
#endif
// clang-format on
