
add_subdirectory(lib)

if(BUILD_TESTING)
    add_subdirectory(benchmarks)
    add_subdirectory(mocking)
    add_subdirectory(testing)
    add_subdirectory(tests)
endif()

if(BUILD_TESTING OR ENABLE_FUZZING)
    add_subdirectory(fuzz)
endif()
