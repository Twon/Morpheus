target_sources(MorpheusCore
    PUBLIC
        FILE_SET HEADERS
        FILES
            bit_cast.hpp
            coro.hpp
            date.hpp
            format.hpp
            expected.hpp
            hive.hpp
            mdspan.hpp
            outptr.hpp
            print.hpp
            ranges.hpp
            ranges_adaptor_closure.hpp
            ranges_to.hpp
            scan.hpp
            source_location.hpp
            stacktrace.hpp
            unreachable.hpp
            utility.hpp
            value_types.hpp
            version.hpp
)

# IntelLLVM on Windows uses MSVC's STL (VS 2022+), while on Linux it uses the host GCC libstdc++
# whose version is independent of the IntelLLVM version. Only mark STL features supported for IntelLLVM on Windows.
if (WIN32)
    set(MORPHEUS_INTELLLVM_WINDOWS_CONFORMANCE_ARGS INTELLLVM_VERSION "2024.0")
else()
    set(MORPHEUS_INTELLLVM_WINDOWS_CONFORMANCE_ARGS)
endif()

morpheus_conformance_check(
    RESULT DATE_SUPPORTED
    MSVC_VERSION "19.26"
    GNU_VERSION "14"
    ${MORPHEUS_INTELLLVM_WINDOWS_CONFORMANCE_ARGS}
)

morpheus_conformance_check(
    RESULT EXPECTED_SUPPORTED
    MSVC_VERSION "19.36"
    GNU_VERSION "13"
    CLANG_VERSION "17"
    APPLECLANG_VERSION "15"
    ${MORPHEUS_INTELLLVM_WINDOWS_CONFORMANCE_ARGS}
)

# Used for <format> and <print> support, so take the greatest version of both from https://en.cppreference.com/w/cpp/compiler_support
morpheus_conformance_check(
    RESULT FORMAT_SUPPORTED
    MSVC_VERSION "19.37"
    GNU_VERSION "14"
    CLANG_VERSION "19"
    ${MORPHEUS_INTELLLVM_WINDOWS_CONFORMANCE_ARGS}
)

set(HIVE_SUPPORTED OFF) # No compiler support yet

morpheus_conformance_check(
    RESULT MDSPAN_SUPPORTED
    MSVC_VERSION "19.39"
    GNU_VERSION "16"
    CLANG_VERSION "18"
    APPLECLANG_VERSION "15"
)

morpheus_conformance_check(
    RESULT OUTPTR_SUPPORTED
    MSVC_VERSION "19.37"
    GNU_VERSION "14"
    CLANG_VERSION "19"
    ${MORPHEUS_INTELLLVM_WINDOWS_CONFORMANCE_ARGS}
)

morpheus_conformance_check(
    RESULT RANGES_SUPPORTED
    MSVC_VERSION "19.29"
    GNU_VERSION "10"
    CLANG_VERSION "16"
    APPLECLANG_VERSION "15"
    ${MORPHEUS_INTELLLVM_WINDOWS_CONFORMANCE_ARGS}
)

morpheus_conformance_check(
    RESULT VALUE_TYPES_SUPPORTED
    GNU_VERSION "16.1" # Gcc must contain a fix for: https://gcc.gnu.org/bugzilla/show_bug.cgi?id=124890
)

if (NOT ${DATE_SUPPORTED})
    find_package(date REQUIRED)
    message(STATUS "Morpheus: Conformance fallback support for date.")
endif (NOT ${DATE_SUPPORTED})

if (NOT ${EXPECTED_SUPPORTED})
    find_package(tl-expected REQUIRED)
    message(STATUS "Morpheus: Conformance fallback support for expected.")
endif (NOT ${EXPECTED_SUPPORTED})

if (NOT ${FORMAT_SUPPORTED})
    find_package(fmt REQUIRED)
    message(STATUS "Morpheus: Conformance fallback support for format.")
endif (NOT ${FORMAT_SUPPORTED})

if (NOT ${HIVE_SUPPORTED})
    find_package(plf_colony REQUIRED)
    message(STATUS "Morpheus: Conformance fallback support for hive.")
endif (NOT ${HIVE_SUPPORTED})

if (NOT ${MDSPAN_SUPPORTED})
    find_package(mdspan REQUIRED)
    message(STATUS "Morpheus: Conformance fallback support for mdspan.")
endif (NOT ${MDSPAN_SUPPORTED})

if (NOT ${OUTPTR_SUPPORTED})
    find_package(out_ptr REQUIRED)
    message(STATUS "Morpheus: Conformance fallback support for out_ptr.")
endif (NOT ${OUTPTR_SUPPORTED})

if (NOT ${RANGES_SUPPORTED})
    find_package(range-v3 REQUIRED)
    message(STATUS "Morpheus: Conformance fallback support for ranges.")
endif (NOT ${RANGES_SUPPORTED})

if (NOT ${VALUE_TYPES_SUPPORTED})
    find_package(value_types REQUIRED)
    message(STATUS "Morpheus: Conformance fallback support for value_types.")
endif (NOT ${VALUE_TYPES_SUPPORTED})

find_package(scn REQUIRED)

# GCC 12 and later (and IntelLLVM using libstdc++ on Linux) must be compiled with support for stacktrace for it to be usable: https://stackoverflow.com/questions/72341483/how-can-i-generate-a-c23-stacktrace-with-gcc-12-1
if((${CMAKE_CXX_COMPILER_ID} STREQUAL "GNU" AND ${CMAKE_CXX_COMPILER_VERSION} VERSION_GREATER_EQUAL 12) OR
   (${CMAKE_CXX_COMPILER_ID} STREQUAL "IntelLLVM" AND LINUX))
    include(CheckCXXSymbolExists)
    check_cxx_symbol_exists(_GLIBCXX_HAVE_STACKTRACE "version" GCC_STACKTRACE_SUPPORTED)
    if(${GCC_STACKTRACE_SUPPORTED})
        message(STATUS "Morpheus: ${CMAKE_CXX_COMPILER_ID} version ${CMAKE_CXX_COMPILER_VERSION} is built with support for stacktrace")
    else()
        message(STATUS "Morpheus: ${CMAKE_CXX_COMPILER_ID} version ${CMAKE_CXX_COMPILER_VERSION} is not built with support for stacktrace")
    endif()
endif()

target_link_libraries(MorpheusCore
    PUBLIC
        $<$<NOT:$<BOOL:${DATE_SUPPORTED}>>:date::date>
        $<$<NOT:$<BOOL:${DATE_SUPPORTED}>>:date::date-tz>
        $<$<NOT:$<BOOL:${FORMAT_SUPPORTED}>>:fmt::fmt>
        $<$<NOT:$<BOOL:${HIVE_SUPPORTED}>>:plf_colony::plf_colony>
        $<$<NOT:$<BOOL:${MDSPAN_SUPPORTED}>>:std::mdspan>
        $<$<NOT:$<BOOL:${OUTPTR_SUPPORTED}>>:out_ptr::out_ptr>
        $<$<NOT:$<BOOL:${RANGES_SUPPORTED}>>:range-v3::range-v3>
        $<$<NOT:$<BOOL:${VALUE_TYPES_SUPPORTED}>>:value_types::value_types>
        scn::scn
        $<$<NOT:$<BOOL:${EXPECTED_SUPPORTED}>>:tl::expected>
        $<$<AND:$<CXX_COMPILER_ID:GNU>,$<BOOL:${GCC_STACKTRACE_SUPPORTED}>,$<VERSION_GREATER_EQUAL:$<CXX_COMPILER_VERSION>,12>,$<VERSION_LESS:$<CXX_COMPILER_VERSION>,14>>:-lstdc++_libbacktrace>
        $<$<AND:$<CXX_COMPILER_ID:GNU>,$<BOOL:${GCC_STACKTRACE_SUPPORTED}>,$<VERSION_GREATER_EQUAL:$<CXX_COMPILER_VERSION>,14>>:-lstdc++exp>
        $<$<AND:$<CXX_COMPILER_ID:IntelLLVM>,$<PLATFORM_ID:Linux>,$<BOOL:${GCC_STACKTRACE_SUPPORTED}>>:-lstdc++exp>
)

target_compile_definitions(MorpheusCore
    PUBLIC
        $<$<PLATFORM_ID:Darwin>:_GNU_SOURCE=1> # Boost stacktrace requires this for MacOS.
)
