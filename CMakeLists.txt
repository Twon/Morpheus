cmake_minimum_required(VERSION 4.4)

file(STRINGS "version.txt" MORPHEUS_VERSION)

project(Morpheus
    VERSION ${MORPHEUS_VERSION}
    DESCRIPTION "A high performance focused game engine using object oriented techniques based in the latest C++"
    LANGUAGES C CXX
)

set(CMAKE_POLICY_DEFAULT_CMP0076 NEW)
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
cmake_policy(SET CMP0076 NEW)
cmake_policy(SET CMP0077 NEW)
cmake_policy(SET CMP0127 NEW)
cmake_policy(SET CMP0135 NEW)
cmake_policy(SET CMP0140 NEW)


#------------------------------------------------------------------------------------------------------------------------------------------
# Standard CMake Includes
include(CTest)
include(FetchContent)
include(GNUInstallDirs)
include(CMakeDependentOption)
include(CMakePackageConfigHelpers)

set(BUILD_SHARED_LIBS NO)

# Include necessary submodules
list(APPEND CMAKE_MODULE_PATH
    ${CMAKE_BINARY_DIR}
    ${PROJECT_SOURCE_DIR}/cmake
    ${PROJECT_SOURCE_DIR}/cmake/modules
)

set(CMAKE_FIND_PACKAGE_PREFER_CONFIG ON)
list(APPEND CMAKE_PREFIX_PATH "${CMAKE_BINARY_DIR}" "${CMAKE_BINARY_DIR}/generators")

include(compiler)

cmake_dependent_option(MORPHEUS_BUILD_GFX "Build graphics, visualisation, and graphics examples" ON "NOT MORPHEUS_COMPILER_IS_FTLC" OFF)

if(WIN32)
    cmake_dependent_option(MORPHEUS_RENDER_SYSTEM_DIRECT_X12 "Build with support for the Dirext X 12 render system" ON "MORPHEUS_BUILD_GFX" OFF)
endif(WIN32)

if(APPLE AND CMAKE_CXX_COMPILER_ID MATCHES ".*Clang.*")
    cmake_dependent_option(MORPHEUS_RENDER_SYSTEM_METAL "Build with support for the Metal render system" ON "MORPHEUS_BUILD_GFX" OFF)
endif(APPLE AND CMAKE_CXX_COMPILER_ID MATCHES ".*Clang.*")

cmake_dependent_option(MORPHEUS_RENDER_SYSTEM_OPENGL4 "Build with support for the Open GL 4.0+ render system" ON "MORPHEUS_BUILD_GFX;NOT \"${CMAKE_CXX_COMPILER_ID}\" STREQUAL \"IntelLLVM\"" OFF)
cmake_dependent_option(MORPHEUS_RENDER_SYSTEM_VULKAN "Build with support for the Vulkan render system" ON "MORPHEUS_BUILD_GFX" OFF)
cmake_dependent_option(MORPHEUS_LINK_WITH_MOLD "Enable the mold linker" ON "LINUX;NOT MORPHEUS_COMPILER_IS_FTLC" OFF)
cmake_dependent_option(MORPHEUS_CODE_COVERAGE "Enable code coverage" ON "NOT MORPHEUS_COMPILER_IS_FTLC;\"${CMAKE_CXX_COMPILER_ID}\" STREQUAL \"Clang\" OR \"${CMAKE_CXX_COMPILER_ID}\" STREQUAL \"GNU\"" OFF)
cmake_dependent_option(MORPHEUS_INCLUDE_NATVIS "Enable inclusion of a natvis files for debugging" ON "\"${CMAKE_CXX_COMPILER_ID}\" STREQUAL \"MSVC\"" OFF)

#------------------------------------------------------------------------------------------------------------------------------------------
# Custom CMake Includes
include(coverage)
include(conformance)
include(documentation)
include(fuzzing)
include(IDESettings)
include(linker)
include(morpheus_add_executable)
include(morpheus_add_fuzz_test)
include(morpheus_add_library)
include(morpheus_add_testing_library)
include(morpheus_add_tests)
include(mutation)
include(sanitisers)
include(third_party)
include(time_trace)

find_package(ClangTidy)
find_package(IWYU)

enable_testing()

#------------------------------------------------------------------------------------------------------------------------------------------
# Offer the user the choice of overriding the installation directories
set(INSTALL_LIBDIR ${CMAKE_INSTALL_LIBDIR} CACHE PATH "Installation directory for libraries")
set(INSTALL_BINDIR ${CMAKE_INSTALL_BINDIR} CACHE PATH "Installation directory for executables")
set(INSTALL_INCLUDEDIR ${CMAKE_INSTALL_INCLUDEDIR} CACHE PATH "Installation directory for header files")

# Build the RPath relative to the executable locations (i.e. from the bin directory, up back to the install root and in to the lib folder.
file(RELATIVE_PATH MORPHEUS_INSTALL_RPATH ${CMAKE_INSTALL_PREFIX}/${INSTALL_BINDIR} ${CMAKE_INSTALL_PREFIX})
if (APPLE)
    set(MORPHEUS_INSTALL_RPATH "@executable_path/${MORPHEUS_INSTALL_RPATH}")
else()
    set(MORPHEUS_INSTALL_RPATH "$ORIGIN/${MORPHEUS_INSTALL_RPATH}")
endif()
file(TO_NATIVE_PATH "${MORPHEUS_INSTALL_RPATH}/${INSTALL_LIBDIR}" MORPHEUS_INSTALL_RPATH )

set(CMAKE_INSTALL_RPATH ${MORPHEUS_INSTALL_RPATH})
set(CMAKE_MACOSX_RPATH 1)
set(CMAKE_BUILD_WITH_INSTALL_RPATH ON)
set(CMAKE_SKIP_BUILD_RPATH  FALSE)

get_property(IS_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(IS_MULTI_CONFIG)
    set(RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/$<CONFIG>)
    set(LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/$<CONFIG>)
    file(RELATIVE_PATH MORPHEUS_RELATIVE_BUILD_RPATH ${RUNTIME_OUTPUT_DIRECTORY} ${LIBRARY_OUTPUT_DIRECTORY})
    if (APPLE)
        set(MORPHEUS_BUILD_RPATH "@executable_path/${MORPHEUS_RELATIVE_BUILD_RPATH}")
    else()
        set(MORPHEUS_BUILD_RPATH "$ORIGIN/${MORPHEUS_RELATIVE_BUILD_RPATH}")
    endif()

    set(CMAKE_BUILD_RPATH ${MORPHEUS_BUILD_RPATH})
    set(CMAKE_BUILD_WITH_INSTALL_RPATH OFF)
endif()
#------------------------------------------------------------------------------------------------------------------------------------------

if(APPLE AND MORPHEUS_BUILD_GFX)
    enable_language(OBJCXX)
endif()

add_subdirectory(libraries)
if(MORPHEUS_BUILD_GFX)
    add_subdirectory(examples)
endif()

if (ENABLE_CODE_COVERAGE)
    enable_code_coverage()
endif()

if (ENABLE_MUTATION_TESTING)
    enable_mutation_testing()
endif()

if (ENABLE_ADDRESS_SANITIZER OR ENABLE_MEMORY_SANITIZER OR ENABLE_THREAD_SANITIZER OR ENABLE_UNDEFINED_BEHAVIOUR_SANITIZER)
    enable_sanitizers()
endif()

if (ENABLE_FUZZING)
    enable_fuzzing()
endif()

if (ENABLE_TIME_TRACE)
    enable_time_trace()
endif()
