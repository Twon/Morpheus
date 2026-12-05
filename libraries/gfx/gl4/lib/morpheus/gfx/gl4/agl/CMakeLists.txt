target_sources(MorpheusGfxGL4
    PUBLIC
        FILE_SET HEADERS
        FILES
            context.hpp
            verify.hpp
    PRIVATE
        context.mm
)

target_compile_definitions(MorpheusGfxGL4
    PUBLIC
        GL_SILENCE_DEPRECATION
)

target_link_libraries(MorpheusGfxGL4
    PUBLIC
        "-framework Cocoa"
)
