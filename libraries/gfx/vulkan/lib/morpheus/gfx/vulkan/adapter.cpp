#include "morpheus/core/conformance/ranges.hpp"
#include "morpheus/core/conformance/ranges_to.hpp"
#include "morpheus/gfx/vulkan/adapter.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <vector>

namespace morpheus::gfx::vulkan
{

namespace
{

static_assert(boost::uuids::uuid::static_size() == VK_UUID_SIZE, "boost::uuids::uuid size must match VK_UUID_SIZE");

// LCOV_EXCL_START
// Requires a live Vulkan loader/ICD and physical device.
auto extractDeviceUuid(vk::raii::PhysicalDevice const& physicalDevice, vk::PhysicalDeviceProperties const& props) -> boost::uuids::uuid
{
    boost::uuids::uuid uuid{};
    if (props.apiVersion >= VK_API_VERSION_1_1 && physicalDevice.getDispatcher()->vkGetPhysicalDeviceProperties2 != nullptr)
    {
        auto const props2 = physicalDevice.getProperties2<vk::PhysicalDeviceProperties2, vk::PhysicalDeviceIDProperties>();
        auto const& idProps = props2.get<vk::PhysicalDeviceIDProperties>();
        conf::ranges::copy(idProps.deviceUUID, uuid.begin());
    }
    if (uuid.is_nil())
    {
        conf::ranges::copy(props.pipelineCacheUUID, uuid.begin());
    }
    return uuid;
}

auto extractDeviceLocalMemory(vk::raii::PhysicalDevice const& physicalDevice) -> std::uint64_t
{
    auto const memProps = physicalDevice.getMemoryProperties();
    std::uint64_t totalMemory = 0;
    for (std::uint32_t i = 0; i < memProps.memoryHeapCount; ++i)
    {
        if (memProps.memoryHeaps[i].flags & vk::MemoryHeapFlagBits::eDeviceLocal)
        {
            totalMemory += memProps.memoryHeaps[i].size;
        }
    }
    return totalMemory;
}

auto createDiscoveryInstance(vk::raii::Context const& context) -> vk::raii::Instance
{
    std::uint32_t apiVersion = VK_API_VERSION_1_0;
    if (context.getDispatcher()->vkEnumerateInstanceVersion != nullptr)
    {
        apiVersion = std::min(context.enumerateInstanceVersion(), static_cast<std::uint32_t>(VK_API_VERSION_1_1));
    }

    vk::ApplicationInfo const applicationInfo("MorpheusAdapterDiscovery", 1, "Morpheus", 1, apiVersion);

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

    vk::InstanceCreateInfo const createInfo(flags, &applicationInfo, {}, extensions);
    return vk::raii::Instance(context, createInfo);
}
// LCOV_EXCL_STOP

} // namespace

Adapter::Adapter(std::string name,
                 std::uint32_t const deviceId,
                 Vendor const vendor,
                 vk::PhysicalDeviceType const deviceType,
                 std::uint64_t const memory,
                 boost::uuids::uuid const deviceUuid,
                 std::uint32_t const apiVersion,
                 std::uint32_t const driverVersion)
    : mName(std::move(name))
    , mDeviceId(deviceId)
    , mVendor(vendor)
    , mDeviceType(deviceType)
    , mMemory(memory)
    , mDeviceUuid(deviceUuid)
    , mApiVersion(apiVersion)
    , mDriverVersion(driverVersion)
{}

// LCOV_EXCL_START
// Requires a Vulkan runtime / GPU driver to construct from a live physical device.
Adapter::Adapter(vk::raii::PhysicalDevice const& physicalDevice)
{
    auto const props = physicalDevice.getProperties();
    mName = std::string(props.deviceName.data());
    mDeviceId = props.deviceID;
    mVendor = vendorFromPciId(props.vendorID).value_or(Vendor::Unknown);
    mDeviceType = props.deviceType;
    mMemory = extractDeviceLocalMemory(physicalDevice);
    mDeviceUuid = extractDeviceUuid(physicalDevice, props);
    mApiVersion = props.apiVersion;
    mDriverVersion = props.driverVersion;
}
// LCOV_EXCL_STOP

auto Adapter::getVideoModes(Monitor const& monitor) const -> VideoModeList
{
    return gfx::enumerateVideoModes(monitor);
}

// LCOV_EXCL_START
// Requires a live Vulkan instance.
auto enumerateAdapters(vk::raii::Instance const& instance) -> AdapterList
{
    AdapterList adapters = instance.enumeratePhysicalDevices() | std::views::transform([](auto const& physicalDevice) { return Adapter(physicalDevice); }) |
                           conf::ranges_to::to<AdapterList>();
    return adapters;
}
// LCOV_EXCL_STOP

auto enumerateAdapters() -> AdapterList
{
    // LCOV_EXCL_START
    // Availability depends on whether a Vulkan loader/ICD is installed on the host.
    try
    {
        vk::raii::Context const context;
        vk::raii::Instance const instance = createDiscoveryInstance(context);
        return enumerateAdapters(instance);
    }
    catch (vk::SystemError const&)
    {
        return {};
    }
    catch (std::runtime_error const&)
    {
        return {};
    }
    // LCOV_EXCL_STOP
}

} // namespace morpheus::gfx::vulkan
