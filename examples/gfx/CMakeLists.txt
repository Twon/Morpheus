add_subdirectory(render_triangle)

find_package(wxWidgets CONFIG QUIET)
if(wxWidgets_FOUND)
    add_subdirectory(external_window_wx)
endif()
