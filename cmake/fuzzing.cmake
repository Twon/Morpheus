#[[
Copyright 2026 Antony Peacock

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

include(targets)

option(ENABLE_FUZZING "Enable coverage-guided fuzz testing with LLVM libFuzzer." OFF)

function(morpheus_check_fuzzer_support)
    if (NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR
            "ENABLE_FUZZING requires LLVM Clang with libFuzzer support, but CMAKE_CXX_COMPILER_ID is '${CMAKE_CXX_COMPILER_ID}'. "
            "On macOS, AppleClang does not ship libFuzzer; use Homebrew LLVM Clang instead.")
    endif()

    set(_fuzzer_probe_src "${CMAKE_BINARY_DIR}/CMakeFiles/morpheus_fuzzer_probe.cpp")
    file(WRITE "${_fuzzer_probe_src}"
        "#include <cstddef>\n"
        "#include <cstdint>\n"
        "extern \"C\" int LLVMFuzzerTestOneInput(std::uint8_t const*, std::size_t) { return 0; }\n"
    )

    set(_fuzzer_probe_link_options -fsanitize=fuzzer)
    set(_fuzzer_extra_link_options "")
    if (LINUX)
        if (MORPHEUS_LINK_WITH_MOLD AND MOLD_BIN)
            list(APPEND _fuzzer_probe_link_options "-fuse-ld=mold")
        else()
            find_program(_morpheus_lld_bin NAMES ld.lld lld)
            if (_morpheus_lld_bin)
                list(APPEND _fuzzer_probe_link_options "-fuse-ld=lld")
                list(APPEND _fuzzer_extra_link_options "-fuse-ld=lld")
            endif()
        endif()
    endif()

    try_compile(MORPHEUS_HAS_LIBFUZZER
        SOURCES "${_fuzzer_probe_src}"
        COMPILE_DEFINITIONS -fsanitize=fuzzer
        LINK_OPTIONS ${_fuzzer_probe_link_options}
        OUTPUT_VARIABLE _fuzzer_probe_output
    )

    set(_fuzzer_extra_link_libraries "")
    if (NOT MORPHEUS_HAS_LIBFUZZER AND LINUX)
        # On Debian/Ubuntu (apt.llvm.org), libclang_rt.fuzzer.a is built against libstdc++
        # (std::__cxx11::*), so linking with -stdlib=libc++ requires libstdc++.so.6 for
        # libFuzzer's internal symbols (no ABI clash with libc++'s std::__1::* symbols).
        # Pass the full library path (or -Wl,-lstdc++) so Clang's driver does not intercept
        # -lstdc++ when -stdlib=libc++ is active, and use mold/lld for order-independent
        # resolution after Clang's implicit libclang_rt.fuzzer.a.
        find_library(_morpheus_libstdcxx NAMES libstdc++.so.6 stdc++)
        set(_fuzzer_stdcxx_link_opts ${_fuzzer_probe_link_options})
        set(_fuzzer_stdcxx_link_libs "")
        if (_morpheus_libstdcxx)
            set(_fuzzer_stdcxx_link_libs "${_morpheus_libstdcxx}")
        else()
            list(APPEND _fuzzer_stdcxx_link_opts "-Wl,-lstdc++")
        endif()

        unset(MORPHEUS_HAS_LIBFUZZER CACHE)
        try_compile(MORPHEUS_HAS_LIBFUZZER
            SOURCES "${_fuzzer_probe_src}"
            COMPILE_DEFINITIONS -fsanitize=fuzzer
            LINK_OPTIONS ${_fuzzer_stdcxx_link_opts}
            LINK_LIBRARIES ${_fuzzer_stdcxx_link_libs}
            OUTPUT_VARIABLE _fuzzer_probe_output
        )
        if (MORPHEUS_HAS_LIBFUZZER)
            if (_morpheus_libstdcxx)
                set(_fuzzer_extra_link_libraries "${_morpheus_libstdcxx}")
            else()
                list(APPEND _fuzzer_extra_link_options "-Wl,-lstdc++")
            endif()
        endif()
    endif()

    set(MORPHEUS_FUZZER_EXTRA_LINK_OPTIONS "${_fuzzer_extra_link_options}" CACHE INTERNAL
        "Extra linker options required by libFuzzer on this toolchain.")
    set(MORPHEUS_FUZZER_EXTRA_LINK_LIBRARIES "${_fuzzer_extra_link_libraries}" CACHE INTERNAL
        "Extra linker libraries required by libFuzzer on this toolchain.")

    if (NOT MORPHEUS_HAS_LIBFUZZER)
        message(FATAL_ERROR
            "ENABLE_FUZZING is ON, but the compiler/linker failed to build a minimal -fsanitize=fuzzer target. "
            "Ensure the LLVM libFuzzer runtime (e.g., libfuzzer-<ver>-dev / libclang-rt-<ver>-dev on Linux or Homebrew LLVM on macOS) is installed.\n"
            "Probe output:\n${_fuzzer_probe_output}")
    endif()
endfunction()

function(enable_fuzzing)
    if (NOT ENABLE_FUZZING)
        return()
    endif()

    morpheus_check_fuzzer_support()

    targets_get_all(RESULT allTargets DIRECTORY ${PROJECT_SOURCE_DIR})
    targets_filter_for_sources(RESULT targetsWithSource TARGETS ${allTargets})

    foreach(target IN LISTS targetsWithSource)
        get_target_property(isFuzzTarget ${target} MORPHEUS_IS_FUZZ_TARGET)
        if (isFuzzTarget)
            if (MORPHEUS_FUZZER_EXTRA_LINK_OPTIONS)
                target_link_options(${target} PRIVATE ${MORPHEUS_FUZZER_EXTRA_LINK_OPTIONS})
            endif()
            if (MORPHEUS_FUZZER_EXTRA_LINK_LIBRARIES)
                target_link_libraries(${target} PRIVATE ${MORPHEUS_FUZZER_EXTRA_LINK_LIBRARIES})
            endif()
            continue()
        endif()

        target_compile_options(${target} PRIVATE -fsanitize=fuzzer-no-link)
        target_link_options(${target} PRIVATE -fsanitize=fuzzer-no-link)
    endforeach()
endfunction()
