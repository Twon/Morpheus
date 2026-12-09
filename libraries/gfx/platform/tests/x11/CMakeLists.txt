find_package(X11 REQUIRED)

target_sources(MorpheusGfxTests
    PRIVATE
        monitor.tests.cpp
        render_window.tests.cpp
)

target_link_libraries(MorpheusGfxTests
    PRIVATE
        X11::X11
)
