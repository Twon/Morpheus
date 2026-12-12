#pragma once

#include <morpheus/core/conformance/version.hpp>

// clang-format off
#if (__cpp_lib_hive >= 202502L)
    #include <hive> // IWYU pragma: export
    namespace morpheus::conf { namespace hv = ::std; }
#else
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wdeprecated-declarations"
    #include <plf_colony.h> // IWYU pragma: export
    #pragma clang diagnostic pop    
    namespace morpheus::conf { 
        namespace hv {
            template<typename T, typename A = ::std::allocator<T>> using hive = ::plf::colony<T, A>;
        }
    }
#endif
// clang-format on
