morpheus_add_tests(
    NAME MorpheusGfxTests
    FOLDER "Libraries/Gfx"
)

target_sources(MorpheusGfxTests
    PRIVATE
        adapter.tests.cpp
        image.tests.cpp
        monitor.tests.cpp
        render_window.tests.cpp
        vendor.tests.cpp
        window_loop.tests.cpp
)

target_link_libraries(MorpheusGfxTests
    PRIVATE
        morpheus::gfx::platform
)

if (APPLE)
    add_subdirectory(macos)
endif(APPLE)

if (WIN32)
    add_subdirectory(win32)
endif(WIN32)

if(UNIX AND NOT APPLE)
    add_subdirectory(x11)
endif(UNIX AND NOT APPLE)
