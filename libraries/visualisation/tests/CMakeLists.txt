morpheus_add_tests(
    NAME MorpheusVisualisationTests
    FOLDER "Libraries/Vis"
)

target_sources(MorpheusVisualisationTests
    PRIVATE
        render_system_factory.tests.cpp
        tui.tests.cpp
)

target_link_libraries(MorpheusVisualisationTests
    PRIVATE
        morpheus::vis
)

find_package(SDL3 CONFIG REQUIRED)

morpheus_add_tests(
    NAME MorpheusExternalWindowTests
    FOLDER "Libraries/Vis"
)

target_sources(MorpheusExternalWindowTests
    PRIVATE
        external_window_sdl.tests.cpp
)

target_link_libraries(MorpheusExternalWindowTests
    PRIVATE
        morpheus::vis
        SDL3::SDL3
)

if(APPLE)
    # Static SDL3's Cocoa video backend uses IOKit, but Conan only links it when the SDL joystick/power subsystems are enabled.
    target_link_libraries(MorpheusExternalWindowTests
        PRIVATE
            "-framework IOKit"
    )
endif()
