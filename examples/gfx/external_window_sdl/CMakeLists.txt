morpheus_add_target(
    TYPE executable
    NAME ExternalWindowSDL
    FOLDER "Examples/Gfx"
    NO_INSTALL
)

target_sources(ExternalWindowSDL
    PRIVATE
        main.cpp
)

target_link_libraries(ExternalWindowSDL
    PRIVATE
        morpheus::vis
        SDL3::SDL3
)

if(APPLE)
    # Static SDL3's Cocoa video backend uses IOKit, but Conan only links it when the SDL joystick/power subsystems are enabled.
    target_link_libraries(ExternalWindowSDL
        PRIVATE
            "-framework IOKit"
    )
endif()
