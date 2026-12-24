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
include(morpheus_add_library)

option(ENABLE_MUTATION_TESTING "Enable mutation testing with Mull." OFF)

set(MORPHEUS_MUTATION_PLUGIN "" CACHE FILEPATH
    "Path to the Mull Clang pass plugin (e.g. /usr/lib/mull-ir-frontend-19).")
set(MORPHEUS_MUTATION_RUNNER "" CACHE FILEPATH
    "Path to the mull-runner executable.")
set(MORPHEUS_MUTATION_CONFIG "${PROJECT_SOURCE_DIR}/mull.yml" CACHE FILEPATH
    "Path to the Mull configuration file (mull.yml).")
set(MORPHEUS_MUTATION_TEST_TARGETS
    "MorpheusCoreTests;MorpheusApplicationTests;MorpheusVisualisationTests"
    CACHE STRING
    "Semicolon-separated list of test executable targets to run under Mull.")
set(MORPHEUS_MUTATION_REPORTERS "IDE;Elements" CACHE STRING
    "Semicolon-separated list of Mull reporters (e.g. IDE, Elements, SQLite, GitHubAnnotations).")
set(MORPHEUS_MUTATION_GIT_DIFF_REF "" CACHE STRING
    "Optional Git ref for incremental diff-based mutation testing (e.g. origin/main).")
set(MORPHEUS_MUTATION_WORKERS "" CACHE STRING
    "Optional number of parallel workers for mull-runner.")

#[=======================================================================[.rst:
enable_mutation_testing
-----------------------

Overview
^^^^^^^^

Instruments compiled Morpheus targets with the Mull LLVM IR pass plugin
(``mull-ir-frontend-<llvm-major>``) and creates custom targets
(``mutation-<TestTarget>`` and the aggregate ``mutation-test``) that invoke
``mull-runner`` against the configured Catch2 test executables.

Requires upstream LLVM/Clang matching the installed Mull package version.

#]=======================================================================]
function(enable_mutation_testing)
    if (NOT ENABLE_MUTATION_TESTING)
        return()
    endif()

    if (NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR
            "Mutation testing with Mull requires Clang (current compiler: ${CMAKE_CXX_COMPILER_ID}).")
    endif()

    if (CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
        message(WARNING
            "Mull requires upstream LLVM/Clang rather than AppleClang; "
            "pass -DMORPHEUS_MUTATION_PLUGIN=... if using a custom LLVM toolchain.")
    endif()

    string(REGEX MATCH "^[0-9]+" _clang_major "${CMAKE_CXX_COMPILER_VERSION}")
    get_filename_component(_compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    get_filename_component(_compiler_prefix "${_compiler_dir}" DIRECTORY)

    if (NOT MORPHEUS_MUTATION_PLUGIN)
        find_file(MORPHEUS_MUTATION_PLUGIN
            NAMES
                "mull-ir-frontend-${_clang_major}"
                "mull-ir-frontend-${_clang_major}.so"
                "mull-ir-frontend-${_clang_major}.dylib"
            HINTS
                "${_compiler_prefix}/lib"
                "/opt/homebrew/opt/mull@${_clang_major}/lib"
                "/usr/local/opt/mull@${_clang_major}/lib"
            PATHS
                /usr/lib
                /usr/local/lib
                /opt/homebrew/lib
        )
    endif()

    if (NOT MORPHEUS_MUTATION_PLUGIN OR NOT EXISTS "${MORPHEUS_MUTATION_PLUGIN}")
        message(FATAL_ERROR
            "Unable to find Mull pass plugin (mull-ir-frontend-${_clang_major}). "
            "Install Mull matching Clang ${_clang_major} or set MORPHEUS_MUTATION_PLUGIN.")
    endif()

    if (NOT MORPHEUS_MUTATION_RUNNER)
        find_program(MORPHEUS_MUTATION_RUNNER
            NAMES
                "mull-runner-${_clang_major}"
                "mull-runner"
            HINTS
                "${_compiler_dir}"
                "/opt/homebrew/opt/mull@${_clang_major}/bin"
                "/usr/local/opt/mull@${_clang_major}/bin"
        )
    endif()

    if (NOT MORPHEUS_MUTATION_RUNNER)
        message(FATAL_ERROR
            "Unable to find mull-runner executable. "
            "Install Mull or set MORPHEUS_MUTATION_RUNNER.")
    endif()

    message(STATUS "Mutation testing enabled with Mull:")
    message(STATUS "  Plugin: ${MORPHEUS_MUTATION_PLUGIN}")
    message(STATUS "  Runner: ${MORPHEUS_MUTATION_RUNNER}")
    message(STATUS "  Config: ${MORPHEUS_MUTATION_CONFIG}")

    if (NOT TARGET MutationTesting)
        morpheus_add_library(
            NAME MutationTesting
            ALIAS mutation::mull
            INTERFACE
            NO_INSTALL
        )

        target_compile_options(MutationTesting
            INTERFACE
                "-fpass-plugin=${MORPHEUS_MUTATION_PLUGIN}"
                "-g"
                "-grecord-command-line"
        )
    endif()

    targets_get_all(RESULT allTargets DIRECTORY ${PROJECT_SOURCE_DIR})
    targets_filter_for_sources(RESULT targetsWithSource TARGETS ${allTargets})

    foreach(target IN LISTS targetsWithSource)
        target_link_libraries(${target} PRIVATE $<BUILD_INTERFACE:mutation::mull>)
    endforeach()

    set(MUTATION_REPORT_DIR "${CMAKE_BINARY_DIR}/mutation")
    file(MAKE_DIRECTORY "${MUTATION_REPORT_DIR}")

    set(_mull_common_args
        "--report-dir=${MUTATION_REPORT_DIR}"
    )

    foreach(_reporter IN LISTS MORPHEUS_MUTATION_REPORTERS)
        list(APPEND _mull_common_args "--reporters=${_reporter}")
    endforeach()

    if (MORPHEUS_MUTATION_GIT_DIFF_REF)
        list(APPEND _mull_common_args
            "--git-project-root=${PROJECT_SOURCE_DIR}"
            "--git-diff-ref=${MORPHEUS_MUTATION_GIT_DIFF_REF}"
        )
    endif()

    if (MORPHEUS_MUTATION_WORKERS)
        list(APPEND _mull_common_args "--workers=${MORPHEUS_MUTATION_WORKERS}")
    endif()

    set(_mutation_suite_targets)
    foreach(testTarget IN LISTS MORPHEUS_MUTATION_TEST_TARGETS)
        if (NOT TARGET ${testTarget})
            message(STATUS "Mutation testing: skipping unavailable target '${testTarget}'.")
            continue()
        endif()

        set(_suite_target "mutation-${testTarget}")
        add_custom_target(${_suite_target}
            COMMAND
                ${CMAKE_COMMAND} -E env
                    "MULL_CONFIG=${MORPHEUS_MUTATION_CONFIG}"
                    "${MORPHEUS_MUTATION_RUNNER}"
                    ${_mull_common_args}
                    "--report-name=${testTarget}"
                    "$<TARGET_FILE:${testTarget}>"
            DEPENDS
                ${testTarget}
            WORKING_DIRECTORY
                "$<TARGET_FILE_DIR:${testTarget}>"
            COMMENT
                "Running Mull mutation tests for ${testTarget}"
            USES_TERMINAL
        )

        list(APPEND _mutation_suite_targets ${_suite_target})
    endforeach()

    add_custom_target(mutation-test
        COMMENT "Running Mull mutation testing across configured suites"
    )
    if (_mutation_suite_targets)
        add_dependencies(mutation-test ${_mutation_suite_targets})
    endif()

endfunction()
