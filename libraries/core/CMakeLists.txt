
add_subdirectory(lib)

if(BUILD_TESTING)
    add_subdirectory(mocking)
    add_subdirectory(testing)
    add_subdirectory(tests)
endif()
