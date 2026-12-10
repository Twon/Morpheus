morpheus_add_tests(
    NAME MorpheusGfxD3D12Tests
    FOLDER "Libraries/Gfx/D3D12"
)

target_link_libraries(MorpheusGfxD3D12Tests
    PRIVATE
        morpheus::gfx::d3d12
)

target_sources(MorpheusGfxD3D12Tests
    PRIVATE
        adapter.tests.cpp
        concept_checks.tests.cpp
        render_system.tests.cpp
        render_window.tests.cpp
        video_mode_list.tests.cpp
)
