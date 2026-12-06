target_sources(MorpheusGfxMetal
    PUBLIC
        FILE_SET HEADERS
        FILES
            adapter.hpp
            render_system.hpp
            render_window.hpp
            video_mode.hpp
    PRIVATE
        adapter.mm
        render_system.mm
        render_window.mm
        video_mode.cpp
)
