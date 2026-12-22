add_subdirectory(boost)
add_subdirectory(fn)
add_subdirectory(std)

target_sources(MorpheusApplication
    PUBLIC
        FILE_SET HEADERS
        FILES
            enum.hpp
            scannable.hpp
)
