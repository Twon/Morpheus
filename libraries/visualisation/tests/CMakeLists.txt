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

find_package(wxWidgets CONFIG REQUIRED)

morpheus_add_tests(
    NAME MorpheusExternalWindowTests
    FOLDER "Libraries/Vis"
)

target_sources(MorpheusExternalWindowTests
    PRIVATE
        external_window_wx.tests.cpp
)

target_link_libraries(MorpheusExternalWindowTests
    PRIVATE
        morpheus::vis
        wxWidgets::wxWidgets
)
