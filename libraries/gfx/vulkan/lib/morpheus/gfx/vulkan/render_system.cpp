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

namespace
{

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
        if (std::strcmp(ext.extensionName.data(), VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME) == 0)
        {
            extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
            flags |= vk::InstanceCreateFlagBits::eEnumeratePortabilityKHR;
            break;
        }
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

    // Prefer exact UUID match when available.
    if (!requested->deviceUuid().is_nil())
    {
        for (auto& device : physicalDevices)
        {
            if (Adapter(device).deviceUuid() == requested->deviceUuid())
            {
                return std::move(device);
            }
        }
    }

    // Fall back to matching (vendor, deviceID).
    for (auto& device : physicalDevices)
    {
        Adapter const candidate(device);
        if (candidate.id() == requested->id() && candidate.vendor() == requested->vendor())
        {
            return std::move(device);
        }
    }

    return std::nullopt;
}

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
// LCOV_EXCL_STOP
//---------------------------------------------------------------------------------------------------------------------

} // namespace morpheus::gfx::vulkan
