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

include(CheckCXXCompilerFlag)
include(morpheus_add_library)
include(targets)

option(ENABLE_TIME_TRACE "Enable compile-time profiling." OFF)
set(TIME_TRACE_GRANULARITY "" CACHE STRING "Optional minimum event duration in microseconds for -ftime-trace-granularity=<N>.")
mark_as_advanced(TIME_TRACE_GRANULARITY)
option(TIME_TRACE_VERBOSE "Enable verbose compile-time tracing (-ftime-trace-verbose) when supported." OFF)
mark_as_advanced(TIME_TRACE_VERBOSE)
set(EXTERNIS_PLUGIN_PATH "" CACHE FILEPATH "Optional path to a pre-built Externis GCC plugin (.so). If empty, Externis is fetched and built automatically.")
mark_as_advanced(EXTERNIS_PLUGIN_PATH)
set(EXTERNIS_GIT_REPOSITORY "https://github.com/royjacobson/externis.git" CACHE STRING "Git repository URL for the Externis GCC plugin.")
mark_as_advanced(EXTERNIS_GIT_REPOSITORY)
set(EXTERNIS_GIT_TAG "8183b75fee573b6ab013485846c58a4546f15491" CACHE STRING "Git commit or tag to check out for the Externis GCC plugin.")
mark_as_advanced(EXTERNIS_GIT_TAG)
option(TIME_TRACE_MSVC_DETAILED "Enable detailed MSVC compile-time diagnostics (/d1reportTime and /d2cgsummary) when supported." OFF)
mark_as_advanced(TIME_TRACE_MSVC_DETAILED)


#[=======================================================================[.rst:
time_trace_prepare_externis
---------------------------

Overview
^^^^^^^^

Locates a pre-built Externis GCC plugin or fetches and builds it against
the active GCC compiler's plugin headers.

.. code-block:: cmake

  time_trace_prepare_externis(
      OUT_PLUGIN_PATH <var>
      [QUIET]
  )

#]=======================================================================]
function(time_trace_prepare_externis)
    set(options QUIET)
    set(oneValueArgs OUT_PLUGIN_PATH)
    set(multiValueArgs)
    cmake_parse_arguments(ARGS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if (NOT ARGS_OUT_PLUGIN_PATH)
        message(FATAL_ERROR "OUT_PLUGIN_PATH parameter must be supplied")
    endif()

    if (NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        message(FATAL_ERROR
            "Externis is a GCC plugin and requires GCC (CMAKE_CXX_COMPILER_ID=${CMAKE_CXX_COMPILER_ID}).")
    endif()

    if (NOT "${EXTERNIS_PLUGIN_PATH}" STREQUAL "")
        if (NOT EXISTS "${EXTERNIS_PLUGIN_PATH}")
            message(FATAL_ERROR "EXTERNIS_PLUGIN_PATH does not exist: '${EXTERNIS_PLUGIN_PATH}'.")
        endif()
        if (NOT ARGS_QUIET)
            message(STATUS "Externis: Using pre-built plugin at ${EXTERNIS_PLUGIN_PATH}")
        endif()
        set(${ARGS_OUT_PLUGIN_PATH} "${EXTERNIS_PLUGIN_PATH}" PARENT_SCOPE)
        return()
    endif()

    execute_process(
        COMMAND "${CMAKE_CXX_COMPILER}" -print-file-name=plugin
        OUTPUT_VARIABLE _gcc_plugin_dir
        OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE _gcc_plugin_dir_rc
    )
    if (NOT _gcc_plugin_dir_rc EQUAL 0 OR NOT EXISTS "${_gcc_plugin_dir}/include/gcc-plugin.h")
        message(FATAL_ERROR
            "GCC plugin headers (gcc-plugin.h) not found under '${_gcc_plugin_dir}/include'. "
            "Install the GCC plugin development package (e.g., gcc-<version>-plugin-dev on Ubuntu/Debian "
            "or gcc-plugin-devel on Fedora/RHEL) to use ENABLE_TIME_TRACE with GCC.")
    endif()

    set(_externis_dir "${CMAKE_BINARY_DIR}/_deps/externis")
    set(_externis_src_dir "${_externis_dir}/src")
    set(_externis_build_dir "${_externis_dir}/build")
    set(_externis_binary_path "${_externis_build_dir}/externis.so")
    set(_externis_stamp_file "${_externis_dir}/source_stamp.txt")
    set(_externis_expected_stamp "${EXTERNIS_GIT_REPOSITORY}\n${EXTERNIS_GIT_TAG}\n")

    set(_externis_needs_build TRUE)
    if (EXISTS "${_externis_binary_path}" AND EXISTS "${_externis_stamp_file}")
        file(READ "${_externis_stamp_file}" _externis_recorded_stamp)
        if (_externis_recorded_stamp STREQUAL "${_externis_expected_stamp}")
            set(_externis_needs_build FALSE)
        endif()
    endif()

    if (_externis_needs_build)
        find_program(GIT_EXECUTABLE git REQUIRED)

        file(REMOVE_RECURSE "${_externis_src_dir}" "${_externis_build_dir}")
        if (NOT ARGS_QUIET)
            message(STATUS "Externis: Cloning ${EXTERNIS_GIT_REPOSITORY} (${EXTERNIS_GIT_TAG})...")
        endif()
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" clone "${EXTERNIS_GIT_REPOSITORY}" "${_externis_src_dir}"
            COMMAND_ERROR_IS_FATAL ANY
        )
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${_externis_src_dir}" checkout --detach "${EXTERNIS_GIT_TAG}"
            COMMAND_ERROR_IS_FATAL ANY
        )

        if (NOT ARGS_QUIET)
            message(STATUS "Externis: Building GCC plugin against ${_gcc_plugin_dir}...")
        endif()
        # Externis includes <gcc-plugin.h> (which pulls in safe-ctype.h poison macros for
        # isspace/toupper/isalnum) before <chrono>. Under GCC 15+ C++20, <chrono> pulls in
        # <bits/chrono_io.h> and <format> which call two-argument std::isspace/toupper/isalnum.
        # Pre-including <chrono> ensures the standard library headers are parsed before safe-ctype.h.
        execute_process(
            COMMAND "${CMAKE_COMMAND}"
                -S "${_externis_src_dir}"
                -B "${_externis_build_dir}"
                -DCMAKE_BUILD_TYPE=Release
                "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}"
                "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
                "-DCMAKE_CXX_FLAGS=-include chrono"
                "-DEXTERNIS_GCC_PLUGIN_DIR=${_gcc_plugin_dir}"
                -DEXTERNIS_BUILD_TEST=OFF
                -DCMAKE_DISABLE_FIND_PACKAGE_fmt=ON
            COMMAND_ERROR_IS_FATAL ANY
        )
        execute_process(
            COMMAND "${CMAKE_COMMAND}" --build "${_externis_build_dir}" --target externis
            COMMAND_ERROR_IS_FATAL ANY
        )
        file(WRITE "${_externis_stamp_file}" "${_externis_expected_stamp}")
    endif()

    if (NOT EXISTS "${_externis_binary_path}")
        message(FATAL_ERROR "Externis plugin was expected to be built at '${_externis_binary_path}'.")
    endif()

    if (NOT ARGS_QUIET)
        message(STATUS "Externis: Shared object file at ${_externis_binary_path}")
    endif()

    set(${ARGS_OUT_PLUGIN_PATH} "${_externis_binary_path}" PARENT_SCOPE)
endfunction()


#[=======================================================================[.rst:
time_trace_detect_compiler_flags
--------------------------------

Overview
^^^^^^^^

Detects and validates the compile-time profiling backend and compiler flags
for the active C++ compiler.

.. code-block:: cmake

  time_trace_detect_compiler_flags(
      OUT_BACKEND <var>
      OUT_FLAGS <var>
      [QUIET]
  )

  ``OUT_BACKEND``
    Variable populated with the selected profiling backend identifier
    (currently ``clang-time-trace`` for Clang, AppleClang, and IntelLLVM).

  ``OUT_FLAGS``
    Variable populated with the validated list of compiler flags.

  ``QUIET``
    Suppress informational status messages.

#]=======================================================================]
function(time_trace_detect_compiler_flags)
    set(options QUIET)
    set(oneValueArgs OUT_BACKEND OUT_FLAGS)
    set(multiValueArgs)
    cmake_parse_arguments(ARGS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if (NOT ARGS_OUT_BACKEND)
        message(FATAL_ERROR "OUT_BACKEND parameter must be supplied")
    endif()
    if (NOT ARGS_OUT_FLAGS)
        message(FATAL_ERROR "OUT_FLAGS parameter must be supplied")
    endif()

    set(detectedBackend "")
    set(detectedFlags)

    if (CMAKE_CXX_COMPILER_ID MATCHES "^(Clang|AppleClang|IntelLLVM)$")
        check_cxx_compiler_flag("-ftime-trace" TIME_TRACE_HAS_FTIME_TRACE)
        if (NOT TIME_TRACE_HAS_FTIME_TRACE)
            message(FATAL_ERROR
                "ENABLE_TIME_TRACE is ON, but compiler ${CMAKE_CXX_COMPILER_ID} (${CMAKE_CXX_COMPILER_VERSION}) "
                "does not support -ftime-trace.")
        endif()

        set(detectedBackend "clang-time-trace")
        list(APPEND detectedFlags "-ftime-trace")

        if (NOT "${TIME_TRACE_GRANULARITY}" STREQUAL "")
            if (NOT TIME_TRACE_GRANULARITY MATCHES "^[0-9]+$")
                message(FATAL_ERROR
                    "TIME_TRACE_GRANULARITY must be a non-negative integer (microseconds), got '${TIME_TRACE_GRANULARITY}'.")
            endif()
            check_cxx_compiler_flag("-ftime-trace-granularity=500" TIME_TRACE_HAS_FTIME_TRACE_GRANULARITY)
            if (TIME_TRACE_HAS_FTIME_TRACE_GRANULARITY)
                list(APPEND detectedFlags "-ftime-trace-granularity=${TIME_TRACE_GRANULARITY}")
            else()
                message(WARNING
                    "Compiler ${CMAKE_CXX_COMPILER_ID} (${CMAKE_CXX_COMPILER_VERSION}) does not support "
                    "-ftime-trace-granularity; ignoring TIME_TRACE_GRANULARITY=${TIME_TRACE_GRANULARITY}.")
            endif()
        endif()

        if (TIME_TRACE_VERBOSE)
            check_cxx_compiler_flag("-ftime-trace-verbose" TIME_TRACE_HAS_FTIME_TRACE_VERBOSE)
            if (TIME_TRACE_HAS_FTIME_TRACE_VERBOSE)
                list(APPEND detectedFlags "-ftime-trace-verbose")
            else()
                message(WARNING
                    "Compiler ${CMAKE_CXX_COMPILER_ID} (${CMAKE_CXX_COMPILER_VERSION}) does not support "
                    "-ftime-trace-verbose; ignoring TIME_TRACE_VERBOSE.")
            endif()
        endif()
    elseif (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        set(_prepare_args OUT_PLUGIN_PATH _externis_plugin_path)
        if (ARGS_QUIET)
            list(APPEND _prepare_args QUIET)
        endif()
        time_trace_prepare_externis(${_prepare_args})

        set(_externis_trace_dir "${CMAKE_BINARY_DIR}/time_trace/gcc")
        file(MAKE_DIRECTORY "${_externis_trace_dir}")

        # Probe in a dedicated scratch directory so reconfiguring never deletes real build traces,
        # and invalidate the cached probe result whenever the plugin path changes.
        if (NOT "${_TIME_TRACE_PROBED_EXTERNIS_PLUGIN}" STREQUAL "${_externis_plugin_path}")
            unset(TIME_TRACE_HAS_EXTERNIS CACHE)
        endif()

        set(_externis_probe_dir "${CMAKE_BINARY_DIR}/CMakeFiles/externis_probe")
        file(MAKE_DIRECTORY "${_externis_probe_dir}")
        set(_externis_probe_flags
            "-fplugin=${_externis_plugin_path} -fplugin-arg-externis-trace-dir=${_externis_probe_dir}"
        )
        check_cxx_compiler_flag("${_externis_probe_flags}" TIME_TRACE_HAS_EXTERNIS)
        file(REMOVE_RECURSE "${_externis_probe_dir}")

        if (NOT TIME_TRACE_HAS_EXTERNIS)
            message(FATAL_ERROR
                "ENABLE_TIME_TRACE is ON, but GCC (${CMAKE_CXX_COMPILER_VERSION}) failed to load "
                "Externis plugin '${_externis_plugin_path}'.")
        endif()
        set(_TIME_TRACE_PROBED_EXTERNIS_PLUGIN "${_externis_plugin_path}" CACHE INTERNAL
            "Externis plugin path validated by TIME_TRACE_HAS_EXTERNIS.")

        # Note: Externis writes random trace_XXXXXX.json filenames into time_trace/gcc, so
        # incremental rebuilds accumulate superseded traces. Run the `time-trace-clean` target
        # followed by a full rebuild when capturing clean profiles locally.
        set(detectedBackend "gcc-externis")
        list(APPEND detectedFlags
            "-fplugin=${_externis_plugin_path}"
            "-fplugin-arg-externis-trace-dir=${_externis_trace_dir}"
        )
    elseif (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        check_cxx_compiler_flag("/Bt+" TIME_TRACE_HAS_MSVC_BT)
        if (NOT TIME_TRACE_HAS_MSVC_BT)
            message(FATAL_ERROR
                "ENABLE_TIME_TRACE is ON, but MSVC (${CMAKE_CXX_COMPILER_VERSION}) does not support /Bt+.")
        endif()

        set(detectedBackend "msvc-bt")
        list(APPEND detectedFlags "/Bt+")

        if (TIME_TRACE_MSVC_DETAILED)
            check_cxx_compiler_flag("/d1reportTime" TIME_TRACE_HAS_MSVC_D1_REPORT_TIME)
            if (TIME_TRACE_HAS_MSVC_D1_REPORT_TIME)
                list(APPEND detectedFlags "/d1reportTime")
            else()
                message(WARNING
                    "MSVC (${CMAKE_CXX_COMPILER_VERSION}) does not support /d1reportTime; ignoring.")
            endif()

            check_cxx_compiler_flag("/d2cgsummary" TIME_TRACE_HAS_MSVC_D2_CGSUMMARY)
            if (TIME_TRACE_HAS_MSVC_D2_CGSUMMARY)
                list(APPEND detectedFlags "/d2cgsummary")
            else()
                message(WARNING
                    "MSVC (${CMAKE_CXX_COMPILER_VERSION}) does not support /d2cgsummary; ignoring.")
            endif()
        endif()
    else()
        message(FATAL_ERROR
            "ENABLE_TIME_TRACE is not yet supported for compiler '${CMAKE_CXX_COMPILER_ID}'. "
            "Currently supported compilers: Clang, AppleClang, IntelLLVM (-ftime-trace), GNU (Externis), MSVC (/Bt+).")
    endif()

    if (NOT ARGS_QUIET)
        message(STATUS "Time trace backend: ${detectedBackend} (flags: ${detectedFlags})")
    endif()

    set(${ARGS_OUT_BACKEND} "${detectedBackend}" PARENT_SCOPE)
    set(${ARGS_OUT_FLAGS} "${detectedFlags}" PARENT_SCOPE)
endfunction()


#[=======================================================================[.rst:
time_trace_target_clean_intermediate_file
-----------------------------------------

Overview
^^^^^^^^

Registers generated per-translation-unit ``.json`` trace files for a target
in ``ADDITIONAL_CLEAN_FILES`` and optionally returns the file list.

Includes C++, C, Objective-C, and Objective-C++ translation units (without
modifying ``targets_get_translation_units`` used by coverage). For Xcode and
Visual Studio generators, per-file traces are written inside generator-specific
object directories and are cleaned by ``time-trace-clean`` directly rather than
via ``CMakeFiles`` paths.

#]=======================================================================]
function(time_trace_target_clean_intermediate_file)
    set(options QUIET)
    set(oneValueArgs TARGET_NAME RETURN_TRACE_FILES)
    set(multiValueArgs)
    cmake_parse_arguments(ARGS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if (NOT ARGS_TARGET_NAME)
        message(FATAL_ERROR "TARGET_NAME parameter must be supplied")
    endif()

    set(traceFiles)
    if (NOT CMAKE_GENERATOR STREQUAL "Xcode" AND NOT CMAKE_GENERATOR MATCHES "^Visual Studio")
        targets_get_translation_units(TARGET ${ARGS_TARGET_NAME} RESULT targetSources)

        set(extraExtensions)
        foreach (extVar IN ITEMS CMAKE_C_SOURCE_FILE_EXTENSIONS CMAKE_OBJC_SOURCE_FILE_EXTENSIONS CMAKE_OBJCXX_SOURCE_FILE_EXTENSIONS)
            if (DEFINED ${extVar})
                list(APPEND extraExtensions ${${extVar}})
            endif()
        endforeach()

        if (extraExtensions)
            list(REMOVE_DUPLICATES extraExtensions)
            get_target_property(targetAllSources ${ARGS_TARGET_NAME} SOURCES)
            set(extraTranslationUnits)
            foreach (srcExt IN LISTS extraExtensions)
                set(filteredTargetSource "${targetAllSources}")
                string(REGEX REPLACE "([][+.*()^])" "\\\\\\1" escapedExt "${srcExt}")
                list(FILTER filteredTargetSource INCLUDE REGEX ".*\\.${escapedExt}$")
                list(APPEND extraTranslationUnits ${filteredTargetSource})
            endforeach()

            if (extraTranslationUnits)
                list(REMOVE_DUPLICATES extraTranslationUnits)
                get_property(isMultiConfig GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
                get_target_property(targetBinaryDir ${ARGS_TARGET_NAME} BINARY_DIR)
                foreach (file IN LISTS extraTranslationUnits)
                    targets_relative_path_of_source(TARGET_NAME ${ARGS_TARGET_NAME} RESULT relFile SOURCE_FILE ${file})
                    if (isMultiConfig)
                        list(APPEND targetSources "${targetBinaryDir}/CMakeFiles/${ARGS_TARGET_NAME}.dir/$<CONFIG>/${relFile}")
                    else()
                        list(APPEND targetSources "${targetBinaryDir}/CMakeFiles/${ARGS_TARGET_NAME}.dir/${relFile}")
                    endif()
                endforeach()
            endif()
        endif()

        if (targetSources)
            list(REMOVE_DUPLICATES targetSources)
        endif()

        foreach (file IN LISTS targetSources)
            list(APPEND traceFiles "${file}.json")
        endforeach()

        if (traceFiles)
            set_property(DIRECTORY APPEND PROPERTY ADDITIONAL_CLEAN_FILES ${traceFiles})
        endif()
    endif()

    if (ARGS_RETURN_TRACE_FILES)
        set(${ARGS_RETURN_TRACE_FILES} "${traceFiles}" PARENT_SCOPE)
    endif()
endfunction()


#[=======================================================================[.rst:
enable_time_trace
-----------------

Overview
^^^^^^^^

Enables compile-time profiling for all compiled Morpheus targets in the
project by creating the ``morpheus::time_trace`` interface target, probing
compiler flag support, registering trace outputs for cleanup, and exposing
optional ``ClangBuildAnalyzer`` helper targets when available.

#]=======================================================================]
function(enable_time_trace)
    set(options QUIET VERBOSE)
    set(oneValueArgs)
    set(multiValueArgs)
    cmake_parse_arguments(ARGS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    set(_detect_args OUT_BACKEND TIME_TRACE_BACKEND OUT_FLAGS TIME_TRACE_COMPILER_FLAGS)
    if (ARGS_QUIET)
        list(APPEND _detect_args QUIET)
    endif()
    time_trace_detect_compiler_flags(${_detect_args})

    set(TIME_TRACE_REPORT_DIR "${CMAKE_BINARY_DIR}/time_trace")
    set(TIME_TRACE_CAPTURE_PATH "${TIME_TRACE_REPORT_DIR}/time_trace.bin")

    # Enable CMake's built-in Instrumentation API to capture whole-build configure,
    # generate, parallel compile, and link timelines in Google Trace JSON format.
    set(_instrumentation_options
        staticSystemInformation
        dynamicSystemInformation
        trace
    )
    set(_instrumentation_data_version "1.1")
    if (CMAKE_VERSION VERSION_GREATER_EQUAL "4.5")
        list(APPEND _instrumentation_options processMetrics)
        set(_instrumentation_data_version "1.2")
    endif()
    cmake_instrumentation(
        API_VERSION 1
        DATA_VERSION ${_instrumentation_data_version}
        HOOKS postCMakeBuild
        OPTIONS ${_instrumentation_options}
    )

    if (NOT TARGET TimeTrace)
        morpheus_add_library(
            NAME TimeTrace
            ALIAS morpheus::time_trace
            INTERFACE
            NO_INSTALL
        )

        target_compile_options(TimeTrace
            INTERFACE
                $<$<COMPILE_LANGUAGE:C,CXX,OBJC,OBJCXX>:${TIME_TRACE_COMPILER_FLAGS}>
        )
    endif()

    targets_get_all(RESULT allTargets DIRECTORY ${PROJECT_SOURCE_DIR})
    if (ARGS_VERBOSE)
        message(STATUS "Time trace: All project targets: ${allTargets}")
    endif()

    targets_filter_for_sources(RESULT targetsWithSource TARGETS ${allTargets})
    if (ARGS_VERBOSE)
        message(STATUS "Time trace: Targets with sources: ${targetsWithSource}")
    endif()

    set(allTraceFiles)
    foreach (target IN LISTS targetsWithSource)
        target_link_libraries(${target} PRIVATE $<BUILD_INTERFACE:morpheus::time_trace>)
        if (TIME_TRACE_BACKEND STREQUAL "clang-time-trace")
            time_trace_target_clean_intermediate_file(TARGET_NAME ${target} RETURN_TRACE_FILES targetTraceFiles)
            list(APPEND allTraceFiles ${targetTraceFiles})
        endif()
    endforeach()

    if (allTraceFiles)
        list(REMOVE_DUPLICATES allTraceFiles)
    endif()

    file(MAKE_DIRECTORY "${TIME_TRACE_REPORT_DIR}")

    set(_time_trace_clean_commands
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${TIME_TRACE_REPORT_DIR}"
    )
    if (TIME_TRACE_BACKEND STREQUAL "gcc-externis")
        list(APPEND _time_trace_clean_commands
            COMMAND ${CMAKE_COMMAND} -E make_directory "${TIME_TRACE_REPORT_DIR}/gcc"
        )
    elseif (CMAKE_GENERATOR STREQUAL "Xcode")
        set(_xcode_clean_script "${CMAKE_BINARY_DIR}/CMakeFiles/time_trace_clean_xcode.cmake")
        file(WRITE "${_xcode_clean_script}"
            "file(GLOB_RECURSE _xcode_json_files \"\${BINARY_DIR}/*.json\")\n"
            "foreach(_json IN LISTS _xcode_json_files)\n"
            "    if(_json MATCHES \"\\\\.build/.*/Objects-normal/[^/]+/[^/]+\\\\.json$\")\n"
            "        file(REMOVE \"\${_json}\")\n"
            "    endif()\n"
            "endforeach()\n"
        )
        list(APPEND _time_trace_clean_commands
            COMMAND ${CMAKE_COMMAND} "-DBINARY_DIR=${CMAKE_BINARY_DIR}" -P "${_xcode_clean_script}"
        )
    elseif (CMAKE_GENERATOR MATCHES "^Visual Studio" AND targetsWithSource)
        set(_vs_target_dirs "")
        foreach (target IN LISTS targetsWithSource)
            get_target_property(targetBinaryDir ${target} BINARY_DIR)
            string(APPEND _vs_target_dirs "    \"${targetBinaryDir}/${target}.dir/$<CONFIG>\"\n")
        endforeach()
        set(_vs_clean_script "${CMAKE_BINARY_DIR}/CMakeFiles/time_trace_clean_$<CONFIG>.cmake")
        file(GENERATE
            OUTPUT "${_vs_clean_script}"
            CONTENT
                "foreach(_dir IN ITEMS\n${_vs_target_dirs})\n"
                "    if(EXISTS \"\${_dir}\")\n"
                "        file(GLOB_RECURSE _vs_json_files \"\${_dir}/*.json\")\n"
                "        if(_vs_json_files)\n"
                "            file(REMOVE \${_vs_json_files})\n"
                "        endif()\n"
                "    endif()\n"
                "endforeach()\n"
        )
        list(APPEND _time_trace_clean_commands
            COMMAND ${CMAKE_COMMAND} -P "${_vs_clean_script}"
        )
    elseif (allTraceFiles)
        set(_trace_files_quoted "")
        foreach (_trace_file IN LISTS allTraceFiles)
            string(APPEND _trace_files_quoted "    \"${_trace_file}\"\n")
        endforeach()
        set(_time_trace_clean_script "${CMAKE_BINARY_DIR}/CMakeFiles/time_trace_clean_$<CONFIG>.cmake")
        file(GENERATE
            OUTPUT "${_time_trace_clean_script}"
            CONTENT "file(REMOVE\n${_trace_files_quoted})\n"
        )
        list(APPEND _time_trace_clean_commands
            COMMAND ${CMAKE_COMMAND} -P "${_time_trace_clean_script}"
        )
    endif()

    add_custom_target(time-trace-clean
        ${_time_trace_clean_commands}
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
        COMMENT "Remove generated compile-time trace files and reports"
    )

    if (TIME_TRACE_BACKEND STREQUAL "clang-time-trace")
        find_program(CLANG_BUILD_ANALYZER_BIN NAMES ClangBuildAnalyzer)
        if (CLANG_BUILD_ANALYZER_BIN)
            if (NOT ARGS_QUIET)
                message(STATUS "Found ClangBuildAnalyzer: ${CLANG_BUILD_ANALYZER_BIN}")
            endif()

            add_custom_target(time-trace-capture
                COMMAND ${CMAKE_COMMAND} -E make_directory "${TIME_TRACE_REPORT_DIR}"
                COMMAND "${CLANG_BUILD_ANALYZER_BIN}" --all "${CMAKE_BINARY_DIR}" "${TIME_TRACE_CAPTURE_PATH}"
                WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
                COMMENT "Capture Clang -ftime-trace JSON files with ClangBuildAnalyzer"
            )

            add_custom_target(time-trace-analyze
                COMMAND "${CLANG_BUILD_ANALYZER_BIN}" --analyze "${TIME_TRACE_CAPTURE_PATH}"
                DEPENDS time-trace-capture
                WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
                COMMENT "Analyze captured compile-time trace with ClangBuildAnalyzer"
            )
        elseif (NOT ARGS_QUIET)
            message(STATUS
                "ClangBuildAnalyzer not found; per-translation-unit .json traces will still be generated "
                "(inspectable in https://ui.perfetto.dev/). Install ClangBuildAnalyzer to enable "
                "time-trace-capture and time-trace-analyze targets.")
        endif()
    endif()
endfunction()
