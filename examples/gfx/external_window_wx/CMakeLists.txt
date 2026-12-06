morpheus_add_target(
    TYPE executable
    NAME ExternalWindowWx
    FOLDER "Examples/Gfx"
    NO_INSTALL
)

target_sources(ExternalWindowWx
    PRIVATE
        main.cpp
)

target_link_libraries(ExternalWindowWx
    PRIVATE
        morpheus::vis
        wxWidgets::wxWidgets
)
