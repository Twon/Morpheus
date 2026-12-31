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
    else()
        message(FATAL_ERROR
            "ENABLE_TIME_TRACE is not yet supported for compiler '${CMAKE_CXX_COMPILER_ID}'. "
            "Currently supported compilers: Clang, AppleClang, IntelLLVM (-ftime-trace).")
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
        time_trace_target_clean_intermediate_file(TARGET_NAME ${target} RETURN_TRACE_FILES targetTraceFiles)
        list(APPEND allTraceFiles ${targetTraceFiles})
    endforeach()

    if (allTraceFiles)
        list(REMOVE_DUPLICATES allTraceFiles)
    endif()

    file(MAKE_DIRECTORY "${TIME_TRACE_REPORT_DIR}")

    set(_time_trace_clean_commands
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${TIME_TRACE_REPORT_DIR}"
    )
    if (CMAKE_GENERATOR STREQUAL "Xcode")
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
