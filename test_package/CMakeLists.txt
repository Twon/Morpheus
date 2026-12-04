cmake_minimum_required(VERSION 3.20)
project(MorpheusTestPackage LANGUAGES CXX)

find_package(Morpheus CONFIG REQUIRED)

add_executable(morpheus_test_package src/main.cpp)

target_link_libraries(morpheus_test_package
    PRIVATE
        morpheus::core
        morpheus::application
        morpheus::gfx::platform
        morpheus::vis
)

target_compile_features(morpheus_test_package PRIVATE cxx_std_23)
set_target_properties(morpheus_test_package
    PROPERTIES
        CXX_EXTENSIONS OFF
)
