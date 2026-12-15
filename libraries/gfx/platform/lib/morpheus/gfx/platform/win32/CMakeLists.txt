target_sources(MorpheusGfxPlatform
    PUBLIC
        FILE_SET HEADERS
        FILES
            error_codes.hpp
            error.hpp
            luid.hpp
            monitor.hpp
            render_window.hpp
    PRIVATE
        error_codes.cpp
        error.cpp
        monitor.cpp
        render_window.cpp
        window_loop.cpp
)

target_link_libraries(MorpheusCore
    PUBLIC
        WIL::WIL
)
