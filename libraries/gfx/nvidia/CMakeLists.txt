add_subdirectory(lib)
add_subdirectory(thirdparty)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
