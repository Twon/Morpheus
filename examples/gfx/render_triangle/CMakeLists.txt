morpheus_add_executable(
    NAME RenderTriangle
    FOLDER "Examples/Gfx"
)

target_include_directories(RenderTriangle
    PRIVATE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
)

target_link_libraries(RenderTriangle
    PRIVATE
        morpheus::application
        morpheus::gfx::platform
        morpheus::vis
)

target_sources(RenderTriangle
    PRIVATE
        main.cpp
)
