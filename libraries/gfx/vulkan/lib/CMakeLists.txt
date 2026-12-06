find_package(VulkanHeaders REQUIRED)

if (NOT ${VulkanHeaders_FOUND})
    message("Vulkan not found on the system.  Unable to support Vulkan based render system.")
    return()
endif()

if(APPLE)
    find_package(moltenvk REQUIRED)
    if (NOT ${moltenvk_FOUND})
        message("Metal VK not found.  Unable to support Vulkan based render system on MacOS.")
        return()
    endif()
endif(APPLE)


morpheus_add_library(
    NAME MorpheusGfxVulkan
    ALIAS morpheus::gfx::vulkan
    FOLDER "Libraries/Gfx/Vulkan"
)

target_include_directories(MorpheusGfxVulkan
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
)

target_compile_definitions(MorpheusGfxVulkan
    PUBLIC
        VK_NO_PROTOTYPES
        VULKAN_HPP_DISPATCH_LOADER_DYNAMIC=1
        # VULKAN_HPP_USE_STD_EXPECTED=1 ; Enable once all compiler support std::expected
)

target_link_libraries(MorpheusGfxVulkan
    PUBLIC
        morpheus::gfx::platform
        Vulkan::Headers
)

# MorpheusGfxVulkan uses Vulkan-Hpp's dynamic loader (VK_NO_PROTOTYPES + VULKAN_HPP_DISPATCH_LOADER_DYNAMIC),
# so it intentionally avoids hard-linking moltenvk::moltenvk; at runtime vk::raii::Context calls dlopen(),
# preferring a system Vulkan loader and falling back to libMoltenVK.dylib.
#
# On macOS, append moltenvk::moltenvk's library directories to consumers' LC_RPATH so dlopen("libMoltenVK.dylib")
# finds the package-provided dylib without requiring DYLD_LIBRARY_PATH. Querying INTERFACE_LINK_DIRECTORIES directly
# preserves any per-configuration generator expressions (including user-defined configurations); filtering out empty
# entries ensures inactive configurations never emit a bare "-Wl,-rpath," flag.
if(APPLE)
    get_target_property(_moltenvk_lib_dirs moltenvk::moltenvk INTERFACE_LINK_DIRECTORIES)
    if(_moltenvk_lib_dirs)
        target_link_options(MorpheusGfxVulkan
            INTERFACE
                "$<LIST:TRANSFORM,$<LIST:FILTER,${_moltenvk_lib_dirs},INCLUDE,.+>,PREPEND,-Wl$<COMMA>-rpath$<COMMA>>"
        )
    endif()
elseif(UNIX)
    find_package(X11 REQUIRED)
    target_include_directories(MorpheusGfxVulkan
        PRIVATE
            ${X11_INCLUDE_DIR}
    )
endif()

set_target_properties(MorpheusGfxVulkan
    PROPERTIES
        WINDOWS_EXPORT_ALL_SYMBOLS TRUE
)

add_subdirectory(morpheus/gfx/vulkan)
