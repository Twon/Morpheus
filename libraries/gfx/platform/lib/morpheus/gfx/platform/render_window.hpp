#pragma once

#include "morpheus/core/base/prerequisites.hpp"
#include "morpheus/gfx/platform/monitor.hpp"
#include "morpheus/gfx/platform/render_target.hpp"

#include <fn/optional.hpp>

#include <compare>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace boost::program_options
{
class options_description;
}

namespace morpheus::gfx
{

/// \struct WindowConfig
///     Configuration structure for windows, will allow for automatic registration of parameter necessary for construction.
struct WindowConfig
{
    std::string windowName = "MorpheusWindow"; /// The name of the window.
    std::uint16_t width = 800;                 /// The width in pixels of the render target.
    std::uint16_t height = 600;                /// The height in pixels of the render target.
    std::uint16_t colourDepth = 32;            /// The colour depth of the pixels of the render target.
    std::uint16_t startX = 0;                  /// The starting X position in pixels of the render window, relative to the target monitor.
    std::uint16_t startY = 0;                  /// The starting Y position in pixels of the render window, relative to the target monitor.
    bool fullScreen = false;                   /// Start the window in full screen mode.
    bool visible = true;                       /// Should the window initially be visible.
    fn::optional<Monitor> monitor;            /// The monitor on which to create the window (defaults to primary if unset).

    void addOptions(boost::program_options::options_description& options);
    void addOptions(boost::program_options::options_description& options, std::span<Monitor const> availableMonitors);
};

/// Format the help description for the `--monitor` command-line option, listing all available monitors.
/// \param[in] monitors
///     Available monitors to display in the option description.
/// \return Formatted help description string.
[[nodiscard]] auto formatMonitorOptionDescription(std::span<Monitor const> monitors) -> std::string;

/// \struct WindowRect
///     Resolved window position and dimensions in global virtual screen coordinates (top-left origin).
struct WindowRect
{
    Monitor::PixelDiff x = 0;
    Monitor::PixelDiff y = 0;
    std::uint16_t width = 0;
    std::uint16_t height = 0;

    [[nodiscard]] constexpr auto operator<=>(WindowRect const& rhs) const noexcept = default;
};

/// Resolve the target monitor for a window configuration against a list of available monitors.
/// \param[in] requested
///     Optional monitor explicitly requested by the caller.
/// \param[in] monitors
///     Available monitors enumerated from the host platform.
/// \return Resolved monitor, or std::nullopt if no monitor is available or an explicitly named monitor without bounds was not found.
[[nodiscard]] auto resolveMonitor(fn::optional<Monitor> const& requested, std::span<Monitor const> monitors) -> fn::optional<Monitor>;

/// Calculate the resolved window rectangle in global virtual screen coordinates for the given configuration and target monitor.
/// \param[in] config
///     The requested window configuration.
/// \param[in] monitor
///     Optional target monitor bounds used to anchor and clamp the window.
/// \return Resolved global window position and clamped dimensions.
[[nodiscard]] auto calculateWindowRect(WindowConfig const& config, fn::optional<Monitor> const& monitor) noexcept -> WindowRect;

/// \class RenderWindow
///     A render window is a specialisation of a render target within the native windowing system
///     of the target platform.
///
class RenderWindow : protected RenderTarget
{
public:
    using Config = WindowConfig;

    /// \name Life cycle
    ///@{
    /// Constructs a render window with the specified parameters.
    /// \param[in] config
    ///     The configuration the Window.
    explicit RenderWindow(Config const& config = Config{});

    RenderWindow(RenderWindow const&) = default;
    auto operator=(RenderWindow const&) -> RenderWindow& = default;

    RenderWindow(RenderWindow&& rhs) noexcept;
    auto operator=(RenderWindow&& rhs) noexcept -> RenderWindow&;

    ~RenderWindow() = default;
    ///@}

    [[nodiscard]] auto name() const noexcept -> auto const& { return mWindowName; }

    //! The width in pixels of the render window.
    [[nodiscard]] auto width() const noexcept -> std::uint16_t { return RenderTarget::width(); }

    //! The height in pixels of the render window.
    [[nodiscard]] auto height() const noexcept -> std::uint16_t { return RenderTarget::height(); }

    //! The colour depth of the pixels of the render window.
    [[nodiscard]] auto colourDepth() const noexcept -> std::uint16_t { return RenderTarget::colourDepth(); }

    //! The location of the start pixel in the X-coordinate screen space of the render window.
    [[nodiscard]] auto startX() const noexcept -> std::uint16_t { return mStartX; }

    //! The location of the start pixel in the Y-coordinate screen space of the render window.
    [[nodiscard]] auto startY() const noexcept -> std::uint16_t { return mStartY; }

    //    bool isHidden() const noexcept
    //    bool isFocus() const noexcept

    /// Query if the window full screen.
    [[nodiscard]] auto fullScreen() const noexcept -> bool { return mFullScreen; }

    /// Query if the window refresh rate in Htz.
    [[nodiscard]] auto refreshRate() const noexcept -> std::uint16_t { return mRefreshRate; }

    /// Query the monitor associated with this render window, if specified or resolved.
    [[nodiscard]] auto monitor() const noexcept -> fn::optional<Monitor> const& { return mMonitor; }

    /// Queries if the window is visible;
    //    bool isVisible() const noexcept

    //    void isHidden(bool const hidden) const noexcept
    //    void isFocus(bool const focus) const noexcept
    //    void isVisible(bool const visible) const noexcept

protected:
    std::uint16_t mStartX = 0;       ///< The starting X position in pixels of the render window.
    std::uint16_t mStartY = 0;       ///< The starting Y position in pixels of the render window.
    std::uint16_t mRefreshRate = 0;  ///< The refresh rate of the render window.
    std::string mWindowName;         ///< The name of the window.
    bool mFullScreen;                ///< Start the window in full screen mode.
    fn::optional<Monitor> mMonitor; ///< The target monitor for the render window.
};

} // namespace morpheus::gfx
