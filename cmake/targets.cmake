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

#[=======================================================================[.rst:
targets_get_all
------------------

Overview
^^^^^^^^

Locates all targets with in a directory and its subdirectories.

.. code-block:: cmake

  targets_get_all(
      [DIRECTORY <directory>]
      [RESULT <result>]
  )

  ``DIRECTORY``
    The ``DIRECTORY`` option specifies the directory to recursively search for targets
    from.

  ``RESULT``
    The ``RESULT`` option is required to store the results of the function.  The list
    of all targets from the specified directory and below.

#]=======================================================================]
function(targets_get_all)
    set(options)
    set(oneValueArgs RESULT DIRECTORY)
    set(multiValueArgs)
    cmake_parse_arguments(ARGS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN} )

    if (NOT ARGS_RESULT)
        message(FATAL_ERROR "RESULT parameter must be supplied")
    endif()
    if (NOT ARGS_DIRECTORY)
        message(FATAL_ERROR "DIRECTORY parameter must be supplied")
    endif()

    set(collectedTargets)
    get_property(subdirs DIRECTORY ${ARGS_DIRECTORY} PROPERTY SUBDIRECTORIES)
    foreach(subdir IN LISTS subdirs)
        targets_get_all(RESULT subTargets DIRECTORY ${subdir})
        list(APPEND collectedTargets ${subTargets})
    endforeach()

    get_directory_property(allTargets DIRECTORY ${ARGS_DIRECTORY} BUILDSYSTEM_TARGETS)
    list(APPEND collectedTargets ${allTargets})
    set(${ARGS_RESULT} ${collectedTargets} PARENT_SCOPE)
endfunction()

#[=======================================================================[.rst:
targets_filter_for_sources
------------------

Overview
^^^^^^^^

Given a list of targets will return a list of targets containing sources to be
compiled.

.. code-block:: cmake

  targets_filter_for_sources(
      [TARGETS <targets...>]
      [RESULT <result>]
  )

  ``TARGETS``
    The ``TARGETS`` option specifies a list of targets to retrieve source files for.

  ``RESULT``
    The ``RESULT`` option is required to store the results of the function.  The list
    of source files for all requested targets.

#]=======================================================================]
function(targets_filter_for_sources)
    set(options)
    set(oneValueArgs RESULT)
    set(multiValueArgs TARGETS)
    cmake_parse_arguments(ARGS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN} )

    if (NOT ARGS_TARGETS)
        message(FATAL_ERROR "TARGETS parameter must be supplied")
    endif()
    if (NOT ARGS_RESULT)
        message(FATAL_ERROR "RESULT parameter must be supplied")
    endif()

    foreach(target IN LISTS ARGS_TARGETS)
        get_target_property(targetSource ${target} SOURCES)
        if (NOT targetSource)
            continue()
        endif()

        # Interface targets can propagate sources in cmake 3.19 onward but not compile directly
        get_target_property(targetType ${target} TYPE)
        if (targetType STREQUAL "INTERFACE_LIBRARY")
            continue()
        endif()

        list(APPEND targets ${target})
    endforeach()
    set(${ARGS_RESULT} ${${ARGS_RESULT}} ${targets} PARENT_SCOPE)

endfunction()


#[=======================================================================[.rst:
targets_get_translation_units
------------------

Overview
^^^^^^^^

For a given target calculate the subset of sources which will produce a translation
unit (the compiler representation of a source file with all
marcos and include statements expanded in place).  Output is a list of resulting
sources in terms of the output location subsequent intermediate files from the
compiler are written too, i.e. a list containing the following inputs would be
transformed as such:

    ${targetSourceDir}/sourcefile.cpp -> ${targetBinaryDir}/CMakeFiles/${targetName}.dir/${file}
    ${targetSourceDir}/subdir/sourcefile.cpp -> ${targetBinaryDir}/CMakeFiles/subdir/${targetName}.dir/${file}
    ${targetBinaryDir}/sourcefile.cpp -> ${targetBinaryDir}/CMakeFiles/${targetName}.dir/${file}

#]=======================================================================]
function(targets_get_translation_units)
    set(options)
    set(oneValueArgs TARGET RESULT)
    set(multiValueArgs)
    cmake_parse_arguments(ARGS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN} )

    if (NOT ARGS_TARGET)
        message(FATAL_ERROR "TARGET parameter must be supplied")
    endif()
    if (NOT ARGS_RESULT)
        message(FATAL_ERROR "RESULT parameter must be supplied")
    endif()

    get_target_property(targetSource ${ARGS_TARGET} SOURCES)

    # CMAKE_CXX_SOURCE_FILE_EXTENSIONS defined in: https://github.com/Kitware/CMake/blob/master/Modules/CMakeCXXCompiler.cmake.in
    foreach(cppExt IN LISTS CMAKE_CXX_SOURCE_FILE_EXTENSIONS)
        # Filter on a copy of the original source list
        set(filteredTargetSource "${targetSource}")
        # Escape any file extensions with special characters (i.e. the '+' in "c++").
        string(REGEX REPLACE "([][+.*()^])" "\\\\\\1" cppExt "${cppExt}")
        list(FILTER filteredTargetSource INCLUDE REGEX ".*\\.${cppExt}$")
        list(APPEND targetTranslationUnits ${filteredTargetSource})
    endforeach()

    get_property(IS_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
    get_target_property(targetBinaryDir ${ARGS_TARGET} BINARY_DIR)
    foreach(file IN LISTS targetTranslationUnits)
        targets_relative_path_of_source(TARGET_NAME ${ARGS_TARGET} RESULT file SOURCE_FILE ${file})
        if(IS_MULTI_CONFIG)
            set(translationUnitLocation "${targetBinaryDir}/CMakeFiles/${ARGS_TARGET}.dir/$<CONFIG>/${file}")
        else()
            set(translationUnitLocation "${targetBinaryDir}/CMakeFiles/${ARGS_TARGET}.dir/${file}")
        endif()
        list(APPEND targetTranslationUnitLocations ${translationUnitLocation})
    endforeach()

    set(${ARGS_RESULT} ${targetTranslationUnitLocations} PARENT_SCOPE)

endfunction()


#[=======================================================================[.rst:
targets_relative_path_of_source
------------------

Overview
^^^^^^^^

#]=======================================================================]
function (targets_relative_path_of_source)
    set(options)
    set(oneValueArgs TARGET_NAME RESULT SOURCE_FILE)
    set(multiValueArgs)
    cmake_parse_arguments(ARGS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN} )

    if (NOT ARGS_TARGET_NAME)
        message(FATAL_ERROR "TARGET_NAME parameter must be supplied")
    endif()
    if (NOT ARGS_RESULT)
        message(FATAL_ERROR "RESULT parameter must be supplied")
    endif()

    get_target_property(targetSrcDir ${ARGS_TARGET_NAME} SOURCE_DIR)
    get_target_property(targetBinaryDir ${ARGS_TARGET_NAME} BINARY_DIR)

    # Generated files should be in the subdirectories of the targets binary directory
    string(REPLACE "${targetBinaryDir}/" "" file "${ARGS_SOURCE_FILE}")

    if(IS_ABSOLUTE ${file})
        file(RELATIVE_PATH file ${targetSrcDir} ${file})
    endif()

    # get the right path for file
    string(REPLACE ".." "__" PATH "${file}")

    set(${ARGS_RESULT} "${PATH}" PARENT_SCOPE)
endfunction()
