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

include(fuzzing)
include(morpheus_add_target)

#[=======================================================================[.rst:
morpheus_add_fuzz_test
----------------------

Overview
^^^^^^^^

Project wrapper for fuzz test executables.

When ``ENABLE_FUZZING`` is ``ON``, links the target with LLVM libFuzzer
(``-fsanitize=fuzzer``) and registers a short, time-bounded CTest smoke run
that reads from ``CORPUS_DIR`` without mutating the checked-in seed directory.

When ``ENABLE_FUZZING`` is ``OFF``, links a lightweight standalone
corpus-replay runner so the fuzz harness compiles on every supported compiler
and replays all files in ``CORPUS_DIR`` deterministically via CTest.

.. code-block:: cmake

  morpheus_add_fuzz_test(
      NAME <name>
      [ALIAS <alias>]
      [FOLDER <folder>]
      [CORPUS_DIR <dir>]
      [DICT <dict_file>]
      [MAX_TOTAL_TIME <seconds>]
      [LABELS <labels...>]
  )

#]=======================================================================]
function(morpheus_add_fuzz_test)
    set(options)
    set(oneValueArgs NAME ALIAS FOLDER CORPUS_DIR DICT MAX_TOTAL_TIME)
    set(multiValueArgs LABELS)
    cmake_parse_arguments(MORPHEUS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if (NOT MORPHEUS_NAME)
        message(FATAL_ERROR "NAME parameter must be supplied")
    endif()

    if (NOT MORPHEUS_MAX_TOTAL_TIME)
        set(MORPHEUS_MAX_TOTAL_TIME 5)
    endif()

    morpheus_add_target(
        TYPE executable
        NAME ${MORPHEUS_NAME}
        ALIAS ${MORPHEUS_ALIAS}
        FOLDER ${MORPHEUS_FOLDER}
        NO_INSTALL
    )

    set_target_properties(${MORPHEUS_NAME}
        PROPERTIES
            MORPHEUS_IS_FUZZ_TARGET TRUE
    )

    if (LINUX)
        set(_morpheus_lsan_supp_file "${PROJECT_SOURCE_DIR}/cmake/sanitizers/lsan.supp")
        set(_morpheus_tsan_supp_file "${PROJECT_SOURCE_DIR}/cmake/sanitizers/tsan.supp")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
            "${_morpheus_lsan_supp_file}"
            "${_morpheus_tsan_supp_file}"
        )
        file(READ "${_morpheus_lsan_supp_file}" MORPHEUS_LSAN_SUPPRESSIONS)
        file(READ "${_morpheus_tsan_supp_file}" MORPHEUS_TSAN_SUPPRESSIONS)
    else()
        set(MORPHEUS_LSAN_SUPPRESSIONS "")
        set(MORPHEUS_TSAN_SUPPRESSIONS "")
    endif()

    if (ENABLE_ADDRESS_SANITIZER)
        set(MORPHEUS_ENABLE_ASAN 1)
    else()
        set(MORPHEUS_ENABLE_ASAN 0)
    endif()
    if (ENABLE_THREAD_SANITIZER)
        set(MORPHEUS_ENABLE_TSAN 1)
    else()
        set(MORPHEUS_ENABLE_TSAN 0)
    endif()
    if (ENABLE_UNDEFINED_BEHAVIOUR_SANITIZER)
        set(MORPHEUS_ENABLE_UBSAN 1)
    else()
        set(MORPHEUS_ENABLE_UBSAN 0)
    endif()

    set(_fuzz_labels FUZZ ${MORPHEUS_LABELS})

    if (ENABLE_FUZZING)
        target_compile_options(${MORPHEUS_NAME} PRIVATE -fsanitize=fuzzer)
        target_link_options(${MORPHEUS_NAME} PRIVATE -fsanitize=fuzzer)
        target_compile_definitions(${MORPHEUS_NAME} PRIVATE MORPHEUS_FUZZING_ENABLED=1)

        set(_morpheus_fuzz_options "${CMAKE_CURRENT_BINARY_DIR}/${MORPHEUS_NAME}_sanitizer_options.cpp")
        configure_file(
            ${PROJECT_SOURCE_DIR}/libraries/core/testing/morpheus/fuzzing/sanitizer_options.cpp.in
            "${_morpheus_fuzz_options}"
            @ONLY
        )
        target_sources(${MORPHEUS_NAME} PRIVATE "${_morpheus_fuzz_options}")

        # Keep libFuzzer's writable output corpus inside the build tree so CTest never dirties the source tree.
        set(_scratch_corpus "${CMAKE_CURRENT_BINARY_DIR}/fuzz_corpus/${MORPHEUS_NAME}")
        file(MAKE_DIRECTORY "${_scratch_corpus}")

        set(_fuzz_cmd $<TARGET_FILE:${MORPHEUS_NAME}> -max_total_time=${MORPHEUS_MAX_TOTAL_TIME})
        if (MORPHEUS_DICT)
            list(APPEND _fuzz_cmd "-dict=${MORPHEUS_DICT}")
        endif()
        list(APPEND _fuzz_cmd "${_scratch_corpus}")
        if (MORPHEUS_CORPUS_DIR)
            list(APPEND _fuzz_cmd "${MORPHEUS_CORPUS_DIR}")
        endif()

        add_test(
            NAME ${MORPHEUS_NAME}
            COMMAND ${_fuzz_cmd}
            WORKING_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}
        )
    else()
        set(_morpheus_replay_main "${CMAKE_CURRENT_BINARY_DIR}/${MORPHEUS_NAME}_replay_main.cpp")
        configure_file(
            ${PROJECT_SOURCE_DIR}/libraries/core/testing/morpheus/fuzzing/replay_main.cpp.in
            "${_morpheus_replay_main}"
            @ONLY
        )
        target_sources(${MORPHEUS_NAME} PRIVATE "${_morpheus_replay_main}")

        list(APPEND _fuzz_labels FUZZ_REPLAY)

        set(_replay_cmd $<TARGET_FILE:${MORPHEUS_NAME}>)
        if (MORPHEUS_CORPUS_DIR)
            list(APPEND _replay_cmd "${MORPHEUS_CORPUS_DIR}")
        endif()

        add_test(
            NAME ${MORPHEUS_NAME}
            COMMAND ${_replay_cmd}
            WORKING_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}
        )
    endif()

    set_property(TEST ${MORPHEUS_NAME} PROPERTY LABELS ${_fuzz_labels})
endfunction()
