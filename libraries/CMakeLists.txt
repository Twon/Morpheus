find_package(Boost REQUIRED)

add_subdirectory(application)
add_subdirectory(core)

if(MORPHEUS_BUILD_GFX)
    add_subdirectory(gfx)
    add_subdirectory(visualisation)
endif()
