add_subdirectory(concepts)
add_subdirectory(ranges)

target_sources(MorpheusCore
    PUBLIC
        FILE_SET HEADERS
        FILES
            unordered_dense.hpp
)
