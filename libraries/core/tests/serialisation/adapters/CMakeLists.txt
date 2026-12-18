add_subdirectory(boost)
add_subdirectory(std)

target_sources(MorpheusCoreTests
    PRIVATE
        expected.tests.cpp
        optional.tests.cpp
)
