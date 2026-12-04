add_subdirectory(concepts)
add_subdirectory(ranges)

target_sources(MorpheusCoreTests
    PRIVATE
        unordered_dense.tests.cpp
)
