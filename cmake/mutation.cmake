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

Instruments compiled Morpheus library targets (and configured test targets so
header-only templates are covered) with the Mull LLVM IR pass plugin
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

    # Clear empty cache entries so find_file / find_program can search, while
    # preserving explicit user-supplied paths.
    if (DEFINED CACHE{MORPHEUS_MUTATION_PLUGIN} AND "${MORPHEUS_MUTATION_PLUGIN}" STREQUAL "")
        unset(MORPHEUS_MUTATION_PLUGIN CACHE)
    endif()
    if (DEFINED CACHE{MORPHEUS_MUTATION_RUNNER} AND "${MORPHEUS_MUTATION_RUNNER}" STREQUAL "")
        unset(MORPHEUS_MUTATION_RUNNER CACHE)
    endif()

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
        DOC "Path to the Mull Clang pass plugin (e.g. /usr/lib/mull-ir-frontend-${_clang_major})."
    )

    if (NOT MORPHEUS_MUTATION_PLUGIN OR NOT EXISTS "${MORPHEUS_MUTATION_PLUGIN}")
        message(FATAL_ERROR
            "Unable to find Mull pass plugin (mull-ir-frontend-${_clang_major}). "
            "Install Mull matching Clang ${_clang_major} or set MORPHEUS_MUTATION_PLUGIN.")
    endif()

    find_program(MORPHEUS_MUTATION_RUNNER
        NAMES
            "mull-runner"
            "mull-runner-${_clang_major}"
        HINTS
            "${_compiler_dir}"
            "/opt/homebrew/opt/mull@${_clang_major}/bin"
            "/usr/local/opt/mull@${_clang_major}/bin"
        DOC "Path to the mull-runner executable."
    )

    if (NOT MORPHEUS_MUTATION_RUNNER)
        message(FATAL_ERROR
            "Unable to find mull-runner executable. "
            "Install Mull or set MORPHEUS_MUTATION_RUNNER.")
    endif()

    if (NOT EXISTS "${MORPHEUS_MUTATION_CONFIG}")
        message(FATAL_ERROR
            "Mull configuration file does not exist: ${MORPHEUS_MUTATION_CONFIG}")
    endif()

    set(MUTATION_REPORT_DIR "${CMAKE_BINARY_DIR}/mutation")
    file(MAKE_DIRECTORY "${MUTATION_REPORT_DIR}")

    # Generate a runner-specific config when incremental git-diff mode is requested
    # so Mull receives gitProjectRoot and gitDiffRef via YAML while compilation keeps
    # using MORPHEUS_MUTATION_CONFIG cleanly.
    set(_mull_runner_config "${MORPHEUS_MUTATION_CONFIG}")
    if (MORPHEUS_MUTATION_GIT_DIFF_REF)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MORPHEUS_MUTATION_CONFIG}")
        file(READ "${MORPHEUS_MUTATION_CONFIG}" _mull_base_config)
        # Strip any existing top-level gitProjectRoot / gitDiffRef keys to avoid duplicate YAML mapping keys.
        string(REGEX REPLACE "(^|\n)[ \t]*(gitProjectRoot|gitDiffRef)[ \t]*:[^\n]*" "" _mull_base_config "${_mull_base_config}")

        # YAML-escape double-quoted scalar values (escape backslashes first).
        string(REPLACE "\\" "\\\\" _mull_git_root "${PROJECT_SOURCE_DIR}")
        string(REPLACE "\"" "\\\"" _mull_git_root "${_mull_git_root}")
        string(REPLACE "\r" "\\r" _mull_git_root "${_mull_git_root}")
        string(REPLACE "\n" "\\n" _mull_git_root "${_mull_git_root}")
        string(REPLACE "\t" "\\t" _mull_git_root "${_mull_git_root}")

        string(REPLACE "\\" "\\\\" _mull_git_diff_ref "${MORPHEUS_MUTATION_GIT_DIFF_REF}")
        string(REPLACE "\"" "\\\"" _mull_git_diff_ref "${_mull_git_diff_ref}")
        string(REPLACE "\r" "\\r" _mull_git_diff_ref "${_mull_git_diff_ref}")
        string(REPLACE "\n" "\\n" _mull_git_diff_ref "${_mull_git_diff_ref}")
        string(REPLACE "\t" "\\t" _mull_git_diff_ref "${_mull_git_diff_ref}")

        set(_mull_runner_config "${MUTATION_REPORT_DIR}/mull-runner.yml")
        file(WRITE "${_mull_runner_config}"
            "${_mull_base_config}\n"
            "# Generated incremental diff settings\n"
            "gitProjectRoot: \"${_mull_git_root}\"\n"
            "gitDiffRef: \"${_mull_git_diff_ref}\"\n"
        )
    endif()

    message(STATUS "Mutation testing enabled with Mull:")
    message(STATUS "  Plugin: ${MORPHEUS_MUTATION_PLUGIN}")
    message(STATUS "  Runner: ${MORPHEUS_MUTATION_RUNNER}")
    message(STATUS "  Config: ${MORPHEUS_MUTATION_CONFIG}")
    if (MORPHEUS_MUTATION_GIT_DIFF_REF)
        message(STATUS "  Runner config (git diff ${MORPHEUS_MUTATION_GIT_DIFF_REF}): ${_mull_runner_config}")
    endif()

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

    # Instrument Morpheus library targets and configured mutation test targets (so
    # header-only templates instantiated by tests are mutated), while skipping
    # third-party code, examples, mocks, and unrelated test binaries.
    foreach(target IN LISTS targetsWithSource)
        get_target_property(_target_src_dir ${target} SOURCE_DIR)
        set(_should_instrument FALSE)
        if (target IN_LIST MORPHEUS_MUTATION_TEST_TARGETS)
            set(_should_instrument TRUE)
        elseif (_target_src_dir MATCHES "/libraries/.*/lib(/|$)" AND NOT _target_src_dir MATCHES "thirdparty")
            set(_should_instrument TRUE)
        endif()

        if (_should_instrument)
            target_link_libraries(${target} PRIVATE $<BUILD_INTERFACE:mutation::mull>)
            get_target_property(_existing_launcher ${target} CXX_COMPILER_LAUNCHER)
            if (_existing_launcher)
                set_target_properties(${target} PROPERTIES
                    CXX_COMPILER_LAUNCHER "${CMAKE_COMMAND};-E;env;MULL_CONFIG=${MORPHEUS_MUTATION_CONFIG};${_existing_launcher}"
                )
            else()
                set_target_properties(${target} PROPERTIES
                    CXX_COMPILER_LAUNCHER "${CMAKE_COMMAND};-E;env;MULL_CONFIG=${MORPHEUS_MUTATION_CONFIG}"
                )
            endif()
        endif()
    endforeach()

    set(_mull_common_args
        "--report-dir=${MUTATION_REPORT_DIR}"
    )

    foreach(_reporter IN LISTS MORPHEUS_MUTATION_REPORTERS)
        list(APPEND _mull_common_args "--reporters=${_reporter}")
    endforeach()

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
                    "MULL_CONFIG=${_mull_runner_config}"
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

    if (NOT _mutation_suite_targets)
        message(FATAL_ERROR
            "Mutation testing enabled, but none of the configured MORPHEUS_MUTATION_TEST_TARGETS "
            "(${MORPHEUS_MUTATION_TEST_TARGETS}) exist in this build.")
    endif()

    add_custom_target(mutation-test
        COMMENT "Running Mull mutation testing across configured suites"
    )
    add_dependencies(mutation-test ${_mutation_suite_targets})

endfunction()
