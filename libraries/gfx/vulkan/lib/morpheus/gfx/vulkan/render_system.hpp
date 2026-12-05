#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/platform/os.hpp>
#include <morpheus/gfx/platform/render_system.hpp>
#include <morpheus/gfx/vulkan/adapter.hpp>
#include <morpheus/gfx/vulkan/version.hpp>

#include <vulkan/vulkan.hpp>
#include <vulkan/vulkan_raii.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morpheus::gfx::vulkan
{

/// \class RenderSystem
///     Rendering system abstraction based upon the Vulkan graphics API.
class RenderSystem : public gfx::RenderSystem
{
public:
    using Window = gfx::os::RenderWindow;
    using RenderWindow = Window;
    using Adapter = vulkan::Adapter;

    RenderSystem(std::string_view appName, std::string_view engineName);

    RenderSystem(RenderSystem const&) = delete;
    RenderSystem& operator=(RenderSystem const&) = delete;

    RenderSystem(RenderSystem&&) = default;
    RenderSystem& operator=(RenderSystem&&) = default;

    /// Get the name of the underlying graphic API.
    [[nodiscard]] static constexpr auto getGraphicsApi() noexcept -> std::string_view;

    /// Get the description of the underlying graphic API.
    [[nodiscard]] static constexpr auto getGraphicsApiDescription() noexcept -> std::string_view;

    /// Enumerate available Vulkan adapters before constructing a RenderSystem.
    [[nodiscard]] static auto enumerateAdapters() -> AdapterList { return vulkan::enumerateAdapters(); }

    /// Create a Vulkan render system using the default physical device.
    [[nodiscard]] static auto create(std::string_view appName = "Morpheus", std::string_view engineName = "Morpheus")
        -> conf::exp::expected<RenderSystem, std::string>;

    /// Create a Vulkan render system bound to a previously discovered adapter.
    [[nodiscard]] static auto create(Adapter const& adapter, std::string_view appName = "Morpheus", std::string_view engineName = "Morpheus")
        -> conf::exp::expected<RenderSystem, std::string>;

    [[nodiscard]] auto adapters() const noexcept -> AdapterList const& { return mAdapters; } // LCOV_EXCL_LINE

    [[nodiscard]] auto selectedAdapter() const noexcept -> std::optional<Adapter> const& { return mSelectedAdapter; } // LCOV_EXCL_LINE

    /// Create a Vulkan presentation surface backed by the given platform render window.
    /// \param[in,out] window
    ///     The platform render window (on macOS, configures and binds its shared CAMetalLayer).
    /// \return
    ///     An expected containing the created vk::raii::SurfaceKHR, or an error message on failure.
    [[nodiscard]] auto createSurface(Window& window) const -> conf::exp::expected<vk::raii::SurfaceKHR, std::string>;

private:
    RenderSystem(std::string_view appName, std::string_view engineName, std::optional<Adapter> const& requestedAdapter);

    vk::raii::Context mContext;                                /// Vulkan context including loader.
    vk::raii::Instance mInstance;                              /// Vulkan instance stores all per instance state.
    std::optional<vk::raii::PhysicalDevice> mPhysicalDevice;   /// Selected Vulkan physical device, if resolved.
    Version mVulkanVersion;                                    /// The instance version of Vulkan available.
    std::vector<vk::ExtensionProperties> mAvailableExtensions; /// The available Vulkan extension properties.
    std::vector<vk::LayerProperties> mAvailableLayers;         /// The available Vulkan layer properties.
    AdapterList mAdapters;
    std::optional<Adapter> mSelectedAdapter;
};

constexpr auto RenderSystem::getGraphicsApi() noexcept -> std::string_view
{
    return "Vulkan";
}

constexpr auto RenderSystem::getGraphicsApiDescription() noexcept -> std::string_view
{
    return "Khronos Vulkan API: Modern, explicit, cross-platform graphics and compute API.";
}

namespace detail
{

/// \brief Resolve the index of the candidate adapter best matching an optional request.
///     Prefers an exact non-nil device UUID match, falling back to matching (vendor, id).
/// \param[in] candidates
///     Available adapters enumerated from a Vulkan instance.
/// \param[in] requested
///     Optional adapter requested by the caller; when empty, selects index 0.
/// \return Index into \p candidates if resolved, or std::nullopt if no candidate matches.
[[nodiscard]] auto findMatchingAdapterIndex(AdapterList const& candidates, std::optional<Adapter> const& requested) -> std::optional<std::size_t>;

} // namespace detail

} // namespace morpheus::gfx::vulkan
