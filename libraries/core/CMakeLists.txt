
add_subdirectory(lib)

option(MORPHEUS_BUILD_BENCHMARKS "Build MorpheusCore benchmarks" OFF)

if(BUILD_TESTING)
    if(MORPHEUS_BUILD_BENCHMARKS)
        add_subdirectory(benchmarks)
    endif()
    add_subdirectory(mocking)
    add_subdirectory(testing)
    add_subdirectory(tests)
endif()

if(BUILD_TESTING OR ENABLE_FUZZING)
    add_subdirectory(fuzz)
endif()
