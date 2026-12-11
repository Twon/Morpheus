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
