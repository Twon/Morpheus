#include "morpheus/core/base/platform.hpp"
#include "morpheus/gfx/vulkan/render_system.hpp"

#include <vulkan/vulkan.h>

#include <algorithm>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

namespace morpheus::gfx::vulkan
{

namespace detail
{

auto findMatchingAdapterIndex(AdapterList const& candidates, std::optional<Adapter> const& requested) -> std::optional<std::size_t>
{
    if (candidates.empty())
    {
        return std::nullopt;
    }

    if (!requested.has_value())
    {
        return std::size_t{0};
    }

    // Prefer exact UUID match when available.
    if (!requested->deviceUuid().is_nil())
    {
        for (std::size_t i = 0; i < candidates.size(); ++i)
        {
            if (candidates[i].deviceUuid() == requested->deviceUuid())
            {
                return i;
            }
        }
    }

    // Fall back to matching (vendor, deviceID).
    for (std::size_t i = 0; i < candidates.size(); ++i)
    {
        if (candidates[i].id() == requested->id() && candidates[i].vendor() == requested->vendor())
        {
            return i;
        }
    }

    return std::nullopt;
}

} // namespace detail

namespace
{

// LCOV_EXCL_START
// Requires a live Vulkan loader/ICD and physical device.
auto createInstance(vk::raii::Context const& context, std::string_view const appName, std::string_view const engineName) -> vk::raii::Instance
{
    std::string const appNameStr(appName);
    std::string const engineNameStr(engineName);

    std::uint32_t apiVersion = VK_API_VERSION_1_0;
    if (context.getDispatcher()->vkEnumerateInstanceVersion != nullptr)
    {
        apiVersion = std::min(context.enumerateInstanceVersion(), static_cast<std::uint32_t>(VK_API_VERSION_1_1));
    }

    vk::ApplicationInfo const applicationInfo(appNameStr.c_str(), 1, engineNameStr.c_str(), 1, apiVersion);

    std::vector<char const*> extensions;
    vk::InstanceCreateFlags flags{};
    for (auto const& ext : context.enumerateInstanceExtensionProperties())
    {
        if (ext.extensionName.data() == std::string_view(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME))
        {
            extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
            flags |= vk::InstanceCreateFlagBits::eEnumeratePortabilityKHR;
        }
        else if (ext.extensionName.data() == std::string_view(VK_KHR_SURFACE_EXTENSION_NAME))
        {
            extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
        }
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
        else if (ext.extensionName.data() == std::string_view(VK_EXT_METAL_SURFACE_EXTENSION_NAME))
        {
            extensions.push_back(VK_EXT_METAL_SURFACE_EXTENSION_NAME);
        }
#endif
    }

    vk::InstanceCreateInfo const instanceCreateInfo(flags, &applicationInfo, {}, extensions);
    return vk::raii::Instance(context, instanceCreateInfo);
}

auto resolvePhysicalDevice(vk::raii::Instance const& instance, std::optional<Adapter> const& requested) -> std::optional<vk::raii::PhysicalDevice>
{
    auto physicalDevices = instance.enumeratePhysicalDevices();
    if (physicalDevices.empty())
    {
        return std::nullopt;
    }

    if (!requested.has_value())
    {
        return std::move(physicalDevices.front());
    }

    AdapterList candidates;
    candidates.reserve(physicalDevices.size());
    for (auto const& device : physicalDevices)
    {
        candidates.emplace_back(device);
    }

    if (auto const index = detail::findMatchingAdapterIndex(candidates, requested); index.has_value())
    {
        return std::move(physicalDevices[*index]);
    }

    return std::nullopt;
}
// LCOV_EXCL_STOP

} // namespace

//---------------------------------------------------------------------------------------------------------------------
// LCOV_EXCL_START
RenderSystem::RenderSystem(std::string_view const appName, std::string_view const engineName)
    : RenderSystem(appName, engineName, std::nullopt)
{}

RenderSystem::RenderSystem(std::string_view const appName, std::string_view const engineName, std::optional<Adapter> const& requestedAdapter)
    : mInstance(createInstance(mContext, appName, engineName))
    , mPhysicalDevice(resolvePhysicalDevice(mInstance, requestedAdapter))
    , mVulkanVersion(mContext.enumerateInstanceVersion())
    , mAvailableExtensions(mContext.enumerateInstanceExtensionProperties())
    , mAvailableLayers(mContext.enumerateInstanceLayerProperties())
    , mAdapters(vulkan::enumerateAdapters(mInstance))
    , mSelectedAdapter(mPhysicalDevice.has_value() ? std::optional<Adapter>(Adapter(*mPhysicalDevice)) : std::nullopt)
{}

auto RenderSystem::create(std::string_view const appName, std::string_view const engineName) -> conf::exp::expected<RenderSystem, std::string>
{
    try
    {
        return RenderSystem(appName, engineName);
    }
    catch (std::exception const& ex)
    {
        return conf::exp::unexpected(std::string(ex.what()));
    }
}

auto RenderSystem::create(Adapter const& adapter, std::string_view const appName, std::string_view const engineName)
    -> conf::exp::expected<RenderSystem, std::string>
{
    try
    {
        RenderSystem system(appName, engineName, adapter);
        if (!system.mPhysicalDevice.has_value())
        {
            return conf::exp::unexpected("Requested Vulkan adapter '" + std::string(adapter.name()) + "' was not found.");
        }
        return system;
    }
    catch (std::exception const& ex)
    {
        return conf::exp::unexpected(std::string(ex.what()));
    }
}

auto RenderSystem::createSurface(Window& window) const -> conf::exp::expected<vk::raii::SurfaceKHR, std::string>
{
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
    auto layerResult = window.ensureMetalLayer();
    if (!layerResult)
    {
        return conf::exp::unexpected(std::move(layerResult).error());
    }

    try
    {
        vk::MetalSurfaceCreateInfoEXT const createInfo{{}, static_cast<CAMetalLayer const*>(layerResult.value())};
        return vk::raii::SurfaceKHR(mInstance, createInfo);
    }
    catch (std::exception const& ex)
    {
        return conf::exp::unexpected(std::string(ex.what()));
    }
#else
    (void)window;
    return conf::exp::unexpected(std::string{"Vulkan surface creation is not implemented for this platform."});
#endif
}
// LCOV_EXCL_STOP
//---------------------------------------------------------------------------------------------------------------------

} // namespace morpheus::gfx::vulkan
