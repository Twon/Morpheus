add_subdirectory(detail)

target_sources(MorpheusGfxPlatform
    PUBLIC
        FILE_SET HEADERS
        FILES
            monitor.hpp
            render_window.hpp
    PRIVATE
        application_delegate.h
        application_delegate.mm
        monitor.mm
        render_window.mm
        window_delegate.h
        window_delegate.mm
        window_loop.mm
)

target_link_libraries(MorpheusGfxPlatform
    PUBLIC
        "-framework Foundation"
        "-framework Cocoa"
        "-framework CoreVideo"
        "-framework QuartzCore"
)
