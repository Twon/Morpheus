find_package(X11 REQUIRED)
find_package(OpenGL COMPONENTS GLX)

target_sources(MorpheusGfxGL4Tests
    PRIVATE
        context.tests.cpp
        render_window.tests.cpp
)

target_link_libraries(MorpheusGfxGL4Tests
    PRIVATE
        X11::X11
)

if(TARGET OpenGL::GLX)
    target_link_libraries(MorpheusGfxGL4Tests
        PRIVATE
            OpenGL::GLX
    )
endif()
