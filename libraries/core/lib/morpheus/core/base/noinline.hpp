#pragma once

#include <morpheus/core/base/compiler.hpp>

/// \def MORPHEUS_FUNCTION_NOINLINE
///     Macro which can be used to signify to the compiler that
///     - The following function must not be inlined into callers
#if (MORPHEUS_COMPILER == MORPHEUS_VISUALSTUDIO_COMPILER)
    #define MORPHEUS_FUNCTION_NOINLINE __declspec(noinline)
#elif (MORPHEUS_COMPILER == MORPHEUS_GNUC_COMPILER)
    #define MORPHEUS_FUNCTION_NOINLINE __attribute__((noinline))
#elif (MORPHEUS_COMPILER == MORPHEUS_CLANG_COMPILER) || (MORPHEUS_COMPILER == MORPHEUS_APPLE_CLANG_COMPILER)
    #define MORPHEUS_FUNCTION_NOINLINE [[gnu::noinline]]
#else
    #define MORPHEUS_FUNCTION_NOINLINE
#endif
