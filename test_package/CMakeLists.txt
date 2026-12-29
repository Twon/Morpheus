cmake_minimum_required(VERSION 3.20)
project(MorpheusTestPackage LANGUAGES CXX)

find_package(Morpheus CONFIG REQUIRED)

option(MORPHEUS_BUILD_GFX "Test graphics and visualisation components" ON)

add_executable(morpheus_test_package src/main.cpp)

target_link_libraries(morpheus_test_package
    PRIVATE
        morpheus::core
        morpheus::application
)

if(MORPHEUS_BUILD_GFX)
    target_link_libraries(morpheus_test_package
        PRIVATE
            morpheus::gfx::platform
            morpheus::vis
    )
    target_compile_definitions(morpheus_test_package PRIVATE MORPHEUS_TEST_PACKAGE_WITH_GFX=1)
endif()

target_compile_features(morpheus_test_package PRIVATE cxx_std_23)
set_target_properties(morpheus_test_package
    PROPERTIES
        CXX_EXTENSIONS OFF
)
