#pragma once

#include "morpheus/gfx/vulkan/video_mode.hpp"
#include <morpheus/core/base/platform.hpp>
#include <morpheus/gfx/platform/monitor.hpp>
#include <morpheus/gfx/platform/vendor.hpp>

#include <boost/uuid/uuid.hpp>
#include <vulkan/vulkan_raii.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace morpheus::gfx::vulkan
{

/// \class Adapter
///     Self-contained value descriptor for an available Vulkan graphics hardware device.
///     Decoupled from VkInstance lifetime so adapters can be queried before creating a RenderSystem.
class Adapter
{
public:
    /// \name Life cycle
    ///@{
    Adapter() = default;

    Adapter(std::string name,
            std::uint32_t deviceId,
            Vendor vendor,
            vk::PhysicalDeviceType deviceType,
            std::uint64_t memory,
            boost::uuids::uuid deviceUuid,
            std::uint32_t apiVersion,
            std::uint32_t driverVersion);

    explicit Adapter(vk::raii::PhysicalDevice const& physicalDevice);
    ///@}

    /// \copydoc morpheus::gfx::Adapter::id()
    [[nodiscard]] auto id() const noexcept -> std::uint32_t { return mDeviceId; }

    /// \copydoc morpheus::gfx::Adapter::name()
    [[nodiscard]] auto name() const noexcept -> std::string_view { return mName; }

    /// \copydoc morpheus::gfx::Adapter::vendor()
    [[nodiscard]] auto vendor() const noexcept -> Vendor { return mVendor; }

    /// Get the Vulkan physical device type (discrete, integrated, virtual, CPU, etc.).
    [[nodiscard]] auto deviceType() const noexcept -> vk::PhysicalDeviceType { return mDeviceType; }

    /// Get the total device-local memory size in bytes.
    [[nodiscard]] auto memory() const noexcept -> std::uint64_t { return mMemory; }

    /// Get the globally unique Vulkan device UUID used to re-match the physical device on RenderSystem creation.
    [[nodiscard]] auto deviceUuid() const noexcept -> boost::uuids::uuid const& { return mDeviceUuid; }

    /// Get the Vulkan API version supported by this physical device.
    [[nodiscard]] auto apiVersion() const noexcept -> std::uint32_t { return mApiVersion; }

    /// Get the vendor-specified driver version of this physical device.
    [[nodiscard]] auto driverVersion() const noexcept -> std::uint32_t { return mDriverVersion; }

    /// Check if this adapter is a discrete GPU.
    [[nodiscard]] auto isDiscrete() const noexcept -> bool { return mDeviceType == vk::PhysicalDeviceType::eDiscreteGpu; }

    /// Check if this adapter is an integrated GPU.
    [[nodiscard]] auto isIntegrated() const noexcept -> bool { return mDeviceType == vk::PhysicalDeviceType::eIntegratedGpu; }

    /// Get the video modes allowed on the adapter for the specified monitor.
    [[nodiscard]] auto getVideoModes(Monitor const& monitor) const -> VideoModeList;

    [[nodiscard]] auto operator<=>(Adapter const& rhs) const noexcept = default;

private:
    std::string mName;
    std::uint32_t mDeviceId = 0;
    Vendor mVendor = Vendor::Unknown;
    vk::PhysicalDeviceType mDeviceType = vk::PhysicalDeviceType::eOther;
    std::uint64_t mMemory = 0;
    boost::uuids::uuid mDeviceUuid = {};
    std::uint32_t mApiVersion = 0;
    std::uint32_t mDriverVersion = 0;
};

using AdapterList = std::vector<Adapter>;

/// Enumerate all available Vulkan adapters using a short-lived discovery VkInstance.
[[nodiscard]] auto enumerateAdapters() -> AdapterList;

/// Enumerate all available Vulkan adapters from an existing VkInstance.
[[nodiscard]] auto enumerateAdapters(vk::raii::Instance const& instance) -> AdapterList;

} // namespace morpheus::gfx::vulkan
