add_subdirectory(detail)

find_package(X11 REQUIRED)
find_package(OpenGL COMPONENTS GLX)

target_sources(MorpheusGfxGL4
    PUBLIC
        FILE_SET HEADERS
        FILES
            context.hpp
            verify.hpp
    PRIVATE
        context.cpp
)

target_link_libraries(MorpheusGfxGL4
    PRIVATE
        X11::X11
)

if(TARGET OpenGL::GLX)
    target_link_libraries(MorpheusGfxGL4
        PRIVATE
            OpenGL::GLX
    )
endif()
