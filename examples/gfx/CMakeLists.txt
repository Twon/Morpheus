add_subdirectory(render_triangle)

find_package(SDL3 CONFIG QUIET)
if(SDL3_FOUND)
    add_subdirectory(external_window_sdl)
endif()
