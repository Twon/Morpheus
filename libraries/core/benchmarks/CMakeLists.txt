find_package(Catch2 REQUIRED)

add_executable(MorpheusCoreBenchmarks)

set_target_properties(MorpheusCoreBenchmarks PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

target_sources(MorpheusCoreBenchmarks
    PRIVATE
        serialisation/serialisation.benchmarks.cpp
)

target_link_libraries(MorpheusCoreBenchmarks
    PRIVATE
        Catch2::Catch2WithMain
        MorpheusCore
)
