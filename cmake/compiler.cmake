#[[
Copyright 2023 Antony Peacock

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
]]

include_guard(GLOBAL)

include(CheckCXXSymbolExists)
include(morpheus_add_library)
include(warnings)

check_cxx_symbol_exists(__FTLC__ "" MORPHEUS_COMPILER_IS_FTLC)

if(MORPHEUS_COMPILER_IS_FTLC AND NOT DEFINED MORPHEUS_COMPILER_FTLC_VERSION)
    execute_process(
        COMMAND "${CMAKE_CXX_COMPILER}" --version
        OUTPUT_VARIABLE _morpheus_ftlc_version_output
        ERROR_VARIABLE _morpheus_ftlc_version_error
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    if(_morpheus_ftlc_version_output MATCHES "([0-9]+\\.[0-9]+(\\.[0-9]+)?)")
        set(MORPHEUS_COMPILER_FTLC_VERSION "${CMAKE_MATCH_1}" CACHE STRING "Detected FTLC compiler version")
    else()
        set(MORPHEUS_COMPILER_FTLC_VERSION "0.0.0" CACHE STRING "Detected FTLC compiler version")
    endif()
    message(STATUS "Morpheus: Detected FTLC compiler version ${MORPHEUS_COMPILER_FTLC_VERSION}")
endif()

morpheus_add_library(
    NAME MorpheusConfig
    ALIAS morpheus::config
    FOLDER "Libraries/Core"
    INTERFACE
)

target_link_libraries(MorpheusConfig
    INTERFACE
        $<$<AND:$<PLATFORM_ID:Linux>,$<NOT:$<BOOL:${MORPHEUS_COMPILER_IS_FTLC}>>>:dl>
        $<$<OR:$<CXX_COMPILER_ID:Clang>,$<CXX_COMPILER_ID:AppleClang>>:-stdlib=libc++>
)

target_compile_options(MorpheusConfig
    INTERFACE
        $<$<CXX_COMPILER_ID:MSVC>:/Zc:__cplusplus> # https://devblogs.microsoft.com/cppblog/msvc-now-correctly-reports-__cplusplus/
        $<$<CXX_COMPILER_ID:MSVC>:/Zc:preprocessor> # Enable preprocessor conformance mode: https://learn.microsoft.com/en-us/cpp/build/reference/zc-preprocessor?view=msvc-170
        $<$<CXX_COMPILER_ID:MSVC>:/EHsc>
        $<$<CXX_COMPILER_ID:MSVC>:${MSVC_WARNINGS}>
        $<$<AND:$<CXX_COMPILER_ID:IntelLLVM>,$<PLATFORM_ID:Windows>>:/EHsc>
        $<$<AND:$<CXX_COMPILER_ID:IntelLLVM>,$<PLATFORM_ID:Windows>>:${INTEL_LLVM_WINDOWS_WARNINGS}>
        $<$<AND:$<CXX_COMPILER_ID:IntelLLVM>,$<NOT:$<PLATFORM_ID:Windows>>>:${INTEL_LLVM_LINUX_WARNINGS}>
        $<$<BOOL:${MORPHEUS_COMPILER_IS_FTLC}>:${FTLC_WARNINGS}>
        $<$<AND:$<CXX_COMPILER_ID:GNU>,$<NOT:$<BOOL:${MORPHEUS_COMPILER_IS_FTLC}>>>:${GCC_WARNINGS}>
        $<$<OR:$<CXX_COMPILER_ID:Clang>,$<CXX_COMPILER_ID:AppleClang>>:${CLANG_WARNINGS}>
        $<$<OR:$<CXX_COMPILER_ID:Clang>,$<CXX_COMPILER_ID:AppleClang>>:-stdlib=libc++> # Clang defaults to libc++ explicit to avoid picking up the system header when GCC and Clang are installed.
)
