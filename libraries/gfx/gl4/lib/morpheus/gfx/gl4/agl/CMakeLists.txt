add_subdirectory(detail)

target_sources(MorpheusGfxGL4
    PUBLIC
        FILE_SET HEADERS
        FILES
            adapter.hpp
            context.hpp
            render_window.hpp
            verify.hpp
    PRIVATE
        adapter.cpp
        context.mm
        render_window.cpp
)

target_compile_definitions(MorpheusGfxGL4
    PUBLIC
        GL_SILENCE_DEPRECATION
)

target_link_libraries(MorpheusGfxGL4
    PUBLIC
        "-framework Cocoa"
)
