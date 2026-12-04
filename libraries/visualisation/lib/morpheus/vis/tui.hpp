#pragma once

#include <morpheus/core/conformance/format.hpp>
#include <morpheus/gfx/platform/concepts/adapter.hpp>
#include <morpheus/gfx/platform/monitor.hpp>
#include <morpheus/gfx/platform/render_window.hpp>
#include <morpheus/gfx/platform/video_mode.hpp>
#include <morpheus/vis/render_system_factory.hpp>

#include <concepts>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace morpheus::vis
{

/// \struct VisualisationConfig
///     Configuration options for setting up a window using a visualisation system
///     configured with a specific render system.
struct VisualisationConfig
{
    API selectedApi = API::Metal;           ///< The graphics API selected for the render system.
    std::string renderSystemName = "Metal"; ///< The display name of the selected render system.

    gfx::WindowConfig windowConfig; ///< The underlying window configuration options.

    bool enableValidationLayers = false; ///< Enable API validation layers or debug runtime.
    bool enableDebugOutput = false;      ///< Enable debug message output.
    bool preferIntegratedGpu = false;    ///< Prefer integrated / low-power GPU over discrete GPU.
    bool enableTearing = false;          ///< Enable tearing / variable refresh rate (VRR).
    bool enableDxil = false;             ///< Enable modern DXIL shader compiler for D3D12.
    bool coreProfile = true;             ///< Use OpenGL Core Profile rather than Compatibility Profile.

    bool vsync = true;                ///< Enable vertical synchronization.
    int msaaSamples = 1;              ///< Multisample anti-aliasing sample count (1 = off, 2, 4, 8).
    int targetFps = 60;               ///< Target frame rate limit (e.g. 30, 60, 120, 144, 0 = unlimited).
    std::string theme = "Dark Slate"; ///< Viewport theme / clear colour profile.
};

/// \struct RenderSystemInfo
///     Descriptor metadata for an available graphics API backend.
struct RenderSystemInfo
{
    API api;                 ///< Underlying graphics API enum value.
    std::string name;        ///< Human-readable API name.
    std::string description; ///< Human-readable API description.
};

/// \struct HardwareAdapterInfo
///     Describes a graphics hardware adapter and its supported video modes.
struct HardwareAdapterInfo
{
    std::string name;                       ///< Display name of the adapter.
    std::string details;                    ///< Additional hardware details text.
    std::vector<gfx::VideoMode> videoModes; ///< Supported display video modes.
};

/// \struct TuiBackend
///     Optional callbacks for supplying render system and hardware adapter queries to Tui.
///     When left empty, Tui queries the real platform hardware and RenderSystemFactory.
struct TuiBackend
{
    std::function<std::vector<RenderSystemInfo>()> queryRenderSystems;                       ///< Optional override for querying available render systems.
    std::function<std::vector<gfx::Monitor>()> queryMonitors;                                ///< Optional override for querying available monitors.
    std::function<std::vector<HardwareAdapterInfo>(API, gfx::Monitor const&)> queryAdapters; ///< Optional override for querying hardware adapters per API and monitor.
};

/// \enum TuiKey
///     Synthetic keyboard inputs accepted by a headless Tui session.
enum class TuiKey
{
    Tab,        ///< Move focus forward.
    ShiftTab,   ///< Move focus backward.
    ArrowUp,    ///< Up arrow key.
    ArrowDown,  ///< Down arrow key.
    ArrowLeft,  ///< Left arrow key.
    ArrowRight, ///< Right arrow key.
    Return,     ///< Enter / Return key.
    Space,      ///< Spacebar key.
    Backspace,  ///< Backspace key.
    Escape,     ///< Escape key (cancels the TUI).
};

/// \class Tui
///     Terminal User Interface runner and headless session controller for configuring visualisation options.
class Tui
{
public:
    /// Construct a TUI session initialised with the given configuration and optional backend hooks.
    /// \param[in] initial
    ///     The initial configuration options.
    /// \param[in] backend
    ///     Optional callbacks overriding render system and hardware adapter discovery.
    explicit Tui(VisualisationConfig const& initial = {}, TuiBackend backend = {});

    /// Destroy the TUI session.
    ~Tui();

    Tui(Tui const&) = delete;
    auto operator=(Tui const&) -> Tui& = delete;

    /// Move-construct a TUI session.
    Tui(Tui&&) noexcept;

    /// Move-assign a TUI session.
    auto operator=(Tui&&) noexcept -> Tui&;

    /// Render the current TUI state into an off-screen text buffer.
    /// \param[in] width
    ///     Target viewport width in columns.
    /// \param[in] height
    ///     Target viewport height in rows.
    /// \return The rendered terminal output as a string.
    [[nodiscard]] auto render(int width = 120, int height = 40) -> std::string;

    /// Dispatch a synthetic special key event to the TUI component hierarchy.
    /// \param[in] key
    ///     The key event to send.
    /// \return True if the event was handled by the UI.
    auto sendKey(TuiKey key) -> bool;

    /// Dispatch a synthetic character input event to the TUI component hierarchy.
    /// \param[in] ch
    ///     The character to send.
    /// \return True if the event was handled by the UI.
    auto sendCharacter(char ch) -> bool;

    /// Dispatch a sequence of character input events to the TUI component hierarchy.
    /// \param[in] text
    ///     The text string to type character by character.
    auto sendText(std::string_view text) -> void;

    /// Get the currently active tab index (0-based).
    /// \return Active tab index.
    [[nodiscard]] auto activeTab() const noexcept -> int;

    /// Query whether the TUI session has finished (either confirmed or cancelled).
    /// \return True if exit was triggered.
    [[nodiscard]] auto isFinished() const noexcept -> bool;

    /// Build the resulting configuration if the user confirmed launch.
    /// \return The configured VisualisationConfig if confirmed, or std::nullopt otherwise.
    [[nodiscard]] auto result() const -> std::optional<VisualisationConfig>;

    /// Run the interactive terminal UI to configure window and visualisation options.
    /// \param[in] initial
    ///     The initial configuration options.
    /// \return std::optional containing the configured VisualisationConfig if confirmed,
    ///         or std::nullopt if cancelled.
    static auto run(VisualisationConfig const& initial = {}) -> std::optional<VisualisationConfig>;

private:
    struct Impl;
    std::unique_ptr<Impl> mImpl;
};

namespace detail
{

/// \brief Convert a narrow string-like adapter name to UTF-8 std::string.
[[nodiscard]] auto toUtf8String(std::string_view str) -> std::string;

/// \brief Convert a wide string-like adapter name to ASCII/UTF-8 std::string.
[[nodiscard]] auto toUtf8String(std::wstring_view wstr) -> std::string;

/// \brief Format rich hardware details from any type satisfying gfx::concepts::Adapter.
template <gfx::concepts::Adapter AdapterT>
[[nodiscard]] auto formatAdapterDetails(AdapterT const& adapter) -> std::string
{
    std::string details;
    if constexpr (std::integral<std::remove_cvref_t<decltype(adapter.id())>>)
    {
        details = conf::fmt::format("Device ID: {:#x}", adapter.id());
    }
    else
    {
        details = conf::fmt::format("Device ID: {}", adapter.id());
    }

    if constexpr (requires { adapter.isLowPower(); })
    {
        if (adapter.isLowPower())
        {
            details += " | Low-Power GPU";
        }
    }
    if constexpr (requires { adapter.isRemovable(); })
    {
        if (adapter.isRemovable())
        {
            details += " | External eGPU";
        }
    }
    if constexpr (requires {
                      adapter.isDiscrete();
                      adapter.isIntegrated();
                  })
    {
        if (adapter.isDiscrete())
        {
            details += " | Discrete GPU";
        }
        else if (adapter.isIntegrated())
        {
            details += " | Integrated GPU";
        }
    }
    if constexpr (requires { adapter.memory(); })
    {
        if (adapter.memory() > 0)
        {
            double const memGb = static_cast<double>(adapter.memory()) / (1024.0 * 1024.0 * 1024.0);
            details += conf::fmt::format(" | Memory: {:.1f} GB", memGb);
        }
    }
    if constexpr (requires { adapter.apiVersion(); })
    {
        if (auto const ver = adapter.apiVersion(); ver > 0)
        {
            auto const major = (ver >> 22U) & 0x7FU;
            auto const minor = (ver >> 12U) & 0x3FFU;
            auto const patch = ver & 0xFFFU;
            details += conf::fmt::format(" | API {}.{}.{}", major, minor, patch);
        }
    }
    return details;
}

/// \brief Convert any type satisfying gfx::concepts::Adapter into HardwareAdapterInfo for a target monitor.
template <gfx::concepts::Adapter AdapterT>
[[nodiscard]] auto toHardwareAdapterInfo(AdapterT const& adapter, gfx::Monitor const& monitor) -> HardwareAdapterInfo
{
    HardwareAdapterInfo info;
    info.name = toUtf8String(adapter.name());
    info.details = formatAdapterDetails(adapter);
    for (auto const& vm : adapter.getVideoModes(monitor))
    {
        info.videoModes.emplace_back(static_cast<std::uint16_t>(vm.width()),
                                     static_cast<std::uint16_t>(vm.height()),
                                     static_cast<std::uint16_t>(vm.colourDepth()),
                                     static_cast<std::uint16_t>(vm.refreshRate()));
    }
    return info;
}

} // namespace detail

} // namespace morpheus::vis
