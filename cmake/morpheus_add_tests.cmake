#[[
Copyright 2022 Antony Peacock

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

include(third_party)

#[=======================================================================[.rst:
morpheus_add_tests
------------------

Overview
^^^^^^^^

Project wrapper around add execcuable for test excuables which groups commonly
associates patterns and allows configuration for common optional settings

.. code-block:: cmake

  morpheus_add_tests(
      [NAME <name>]
      [ALIAS <alias>]
      [FOLDER <folder>]
      [LABELS <labels...>]
  )
   -- Generates test executable targets with default build directories and settings.

  ``NAME``
    The ``NAME`` option is required to provide the internal name for the library.

  ``ALIAS``
    The ``ALIAS`` parameter can be optional provided to give the external name for
    the test execcutable.

  ``FOLDER``
    The ``FOLDER`` option provides a folder location for the target within an IDE.

  ``LABELS``
    The ``LABELS`` option provides a list of labels to apply to the the test suite.

#]=======================================================================]
function(morpheus_add_tests)
    set(options)
    set(oneValueArgs NAME ALIAS FOLDER)
    set(multiValueArgs LABELS)
    cmake_parse_arguments(MORPHEUS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})
    if (NOT MORPHEUS_NAME)
        message(FATAL_ERROR "NAME parameter must be supplied")
    endif()

    morpheus_add_target(
        TYPE executable
        NAME ${MORPHEUS_NAME}
        ALIAS ${MORPHEUS_ALIAS}
        FOLDER ${MORPHEUS_FOLDER}
        NO_INSTALL
    )

    if (NOT Catch2::Catch2)
        find_package(Catch2 3 REQUIRED)
    endif(NOT Catch2::Catch2)

    target_link_libraries(${MORPHEUS_NAME}
        PRIVATE
             morpheus::core::testing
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

    set(_morpheus_test_main "${CMAKE_CURRENT_BINARY_DIR}/${MORPHEUS_NAME}_main.cpp")
    configure_file(${PROJECT_SOURCE_DIR}/libraries/core/testing/morpheus/catch2/main.cpp.in "${_morpheus_test_main}" @ONLY)
    target_sources(${MORPHEUS_NAME}
        PRIVATE
            "${_morpheus_test_main}"
    )

    add_test(
        NAME ${MORPHEUS_NAME}
        COMMAND ${MORPHEUS_NAME}
        WORKING_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})

    if (MORPHEUS_LABELS)
        set_property(TEST ${MORPHEUS_NAME} PROPERTY LABELS ${MORPHEUS_LABELS})
    endif()

    include(Catch)
    # Only forward LABELS when set: an empty LABELS value would swallow Catch's own SKIP_RETURN_CODE 4 property
    # (turning it into a label), causing tests that SKIP() to be reported as failures by CTest.
    if (MORPHEUS_LABELS)
        catch_discover_tests(${MORPHEUS_NAME} PROPERTIES LABELS ${MORPHEUS_LABELS})
    else()
        catch_discover_tests(${MORPHEUS_NAME})
    endif()

endfunction()
