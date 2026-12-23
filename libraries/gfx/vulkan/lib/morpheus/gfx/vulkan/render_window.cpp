#include "morpheus/core/base/platform.hpp"
#include "morpheus/gfx/vulkan/render_window.hpp"

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
    #include <vulkan/vulkan_metal.h>
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS)
    #include <vulkan/vulkan_win32.h>
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    #include <X11/Xlib.h>
    #include <vulkan/vulkan_xlib.h>
#endif

#include <exception>
#include <string>
#include <utility>

namespace morpheus::gfx::vulkan
{

namespace
{

[[nodiscard]] auto createPlatformSurface(vk::raii::Instance const& instance, gfx::os::RenderWindow& window)
    -> conf::exp::expected<vk::raii::SurfaceKHR, std::string>
{
    try
    {
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
        auto layerResult = window.ensureMetalLayer();
        if (!layerResult)
        {
            return conf::exp::unexpected(std::move(layerResult).error()); // LCOV_EXCL_LINE
        }

        auto const createMetalSurface = reinterpret_cast<PFN_vkCreateMetalSurfaceEXT>(instance.getProcAddr("vkCreateMetalSurfaceEXT"));
        if (createMetalSurface == nullptr)
        {
            return conf::exp::unexpected(std::string{"Failed to resolve vkCreateMetalSurfaceEXT; ensure VK_EXT_metal_surface is enabled."}); // LCOV_EXCL_LINE
        }

        VkMetalSurfaceCreateInfoEXT const createInfo{
            .sType = VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT,
            .pNext = nullptr,
            .flags = 0,
            .pLayer = static_cast<CAMetalLayer const*>(layerResult.value()),
        };

        VkSurfaceKHR rawSurface = VK_NULL_HANDLE;
        if (VkResult const result = createMetalSurface(static_cast<VkInstance>(*instance), &createInfo, nullptr, &rawSurface); result != VK_SUCCESS)
        {
            return conf::exp::unexpected("Failed to create Vulkan Metal surface: " + vk::to_string(static_cast<vk::Result>(result))); // LCOV_EXCL_LINE
        }

        return vk::raii::SurfaceKHR(instance, rawSurface);
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS)
        auto const createWin32Surface = reinterpret_cast<PFN_vkCreateWin32SurfaceKHR>(instance.getProcAddr("vkCreateWin32SurfaceKHR"));
        if (createWin32Surface == nullptr)
        {
            return conf::exp::unexpected(std::string{"Failed to resolve vkCreateWin32SurfaceKHR; ensure VK_KHR_win32_surface is enabled."}); // LCOV_EXCL_LINE
        }

        HINSTANCE const hInstance = window.getInstance();
        HWND const hWnd = window.getHandle();
        if (hInstance == nullptr || hWnd == nullptr)
        {
            return conf::exp::unexpected(std::string{"Failed to create Vulkan Win32 surface: invalid Win32 window or module handle."}); // LCOV_EXCL_LINE
        }

        VkWin32SurfaceCreateInfoKHR const createInfo{
            .sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR,
            .pNext = nullptr,
            .flags = 0,
            .hinstance = hInstance,
            .hwnd = hWnd,
        };

        VkSurfaceKHR rawSurface = VK_NULL_HANDLE;
        if (VkResult const result = createWin32Surface(static_cast<VkInstance>(*instance), &createInfo, nullptr, &rawSurface); result != VK_SUCCESS)
        {
            return conf::exp::unexpected("Failed to create Vulkan Win32 surface: " + vk::to_string(static_cast<vk::Result>(result))); // LCOV_EXCL_LINE
        }

        return vk::raii::SurfaceKHR(instance, rawSurface);
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
        auto const createXlibSurface = reinterpret_cast<PFN_vkCreateXlibSurfaceKHR>(instance.getProcAddr("vkCreateXlibSurfaceKHR"));
        if (createXlibSurface == nullptr)
        {
            return conf::exp::unexpected(std::string{"Failed to resolve vkCreateXlibSurfaceKHR; ensure VK_KHR_xlib_surface is enabled."}); // LCOV_EXCL_LINE
        }

        ::Display* const display = window.getDisplay();
        ::Window const xWindow = window.getHandle();
        if (display == nullptr || xWindow == 0)
        {
            return conf::exp::unexpected(std::string{"Failed to create Vulkan Xlib surface: invalid X11 display or window handle."}); // LCOV_EXCL_LINE
        }

        VkXlibSurfaceCreateInfoKHR const createInfo{
            .sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR,
            .pNext = nullptr,
            .flags = 0,
            .dpy = display,
            .window = xWindow,
        };

        VkSurfaceKHR rawSurface = VK_NULL_HANDLE;
        if (VkResult const result = createXlibSurface(static_cast<VkInstance>(*instance), &createInfo, nullptr, &rawSurface); result != VK_SUCCESS)
        {
            return conf::exp::unexpected("Failed to create Vulkan Xlib surface: " + vk::to_string(static_cast<vk::Result>(result))); // LCOV_EXCL_LINE
        }

        return vk::raii::SurfaceKHR(instance, rawSurface);
#else
        // LCOV_EXCL_START
        (void)instance;
        (void)window;
        return conf::exp::unexpected(std::string{"Vulkan presentation surface creation is not supported on this platform."});
        // LCOV_EXCL_STOP
#endif
    }
    // LCOV_EXCL_START
    catch (std::exception const& ex)
    {
        return conf::exp::unexpected(std::string(ex.what()));
    }
    // LCOV_EXCL_STOP
}

} // namespace

RenderWindow::RenderWindow(gfx::os::RenderWindow&& window, vk::raii::SurfaceKHR&& surface) noexcept
    : mWindow(std::move(window))
    , mSurface(std::move(surface))
{}

auto RenderWindow::operator=(RenderWindow&& rhs) noexcept -> RenderWindow&
{
    if (this != &rhs)
    {
        // Destroy the existing Vulkan surface while its underlying native window is still alive,
        // then transfer the new window and surface ownership.
        mSurface.clear();
        mWindow = std::move(rhs.mWindow);
        mSurface = std::move(rhs.mSurface);
    }
    return *this;
}

auto RenderWindow::create(vk::raii::Instance const& instance, Config const& config) -> Expected
{
    auto windowResult = gfx::os::RenderWindow::create(config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    gfx::os::RenderWindow window(std::move(windowResult).value());
    auto surfaceResult = createPlatformSurface(instance, window);
    if (!surfaceResult)
    {
        return conf::exp::unexpected(std::move(surfaceResult).error()); // LCOV_EXCL_LINE
    }

    return Expected(RenderWindow(std::move(window), std::move(surfaceResult).value()));
}

auto RenderWindow::attach(vk::raii::Instance const& instance, WindowHandle const handle, Config const& config) -> Expected
{
    auto windowResult = gfx::os::RenderWindow::attach(handle, config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    gfx::os::RenderWindow window(std::move(windowResult).value());
    auto surfaceResult = createPlatformSurface(instance, window);
    if (!surfaceResult)
    {
        return conf::exp::unexpected(std::move(surfaceResult).error()); // LCOV_EXCL_LINE
    }

    return Expected(RenderWindow(std::move(window), std::move(surfaceResult).value()));
}

auto RenderWindow::close() noexcept -> void
{
    bool const isExternallyAttached = !mWindow.ownsHandle() && mWindow.getHandle() != WindowHandle{};
    if (isExternallyAttached)
    {
        return;
    }

    // Destroy the Vulkan presentation surface while its underlying native window is still alive.
    mSurface.clear();
    mWindow.close();
}

} // namespace morpheus::gfx::vulkan
