#pragma once

#include <morpheus/core/concurrency/generator.hpp>
#include <morpheus/gfx/platform/monitor.hpp>
#include <morpheus/gfx/platform/vendor.hpp>
#include <morpheus/gfx/platform/video_mode.hpp>

#include <compare>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace morpheus::gfx::gl4::agl
{

/// \class Adapter
///     Describes an available Apple OpenGL (CGL) graphics renderer on macOS.
class Adapter
{
public:
    /// \struct Description
    ///     Self-contained value descriptor for constructing an AGL Adapter.
    struct Description
    {
        std::uint32_t rendererId = 0;     ///< CGL renderer identifier (kCGLRPRendererID / kCGLPFARendererID).
        std::string name;                 ///< Renderer display name (GL_RENDERER).
        Vendor vendor = Vendor::Unknown;  ///< Hardware vendor classification.
        std::string vendorName;           ///< Raw OpenGL vendor string (GL_VENDOR).
        std::string version;              ///< Raw OpenGL version string (GL_VERSION).
        std::uint64_t registryId = 0;     ///< 64-bit IOKit GPU registry ID (kCGLRPRegistryIDLow / High).
        std::uint64_t memory = 0;         ///< Video memory size in bytes (kCGLRPVideoMemoryMegabytes).
        std::uint64_t textureMemory = 0;  ///< Texture memory size in bytes (kCGLRPTextureMemoryMegabytes).
        std::uint32_t displayMask = 0;    ///< OpenGL display mask supported by this renderer (kCGLRPDisplayMask).
        std::uint32_t majorGLVersion = 0; ///< Maximum supported major OpenGL version (kCGLRPMajorGLVersion).
        bool isAccelerated = false;       ///< True if the renderer is hardware accelerated (kCGLRPAccelerated).
        bool isOnline = false;            ///< True if the renderer is currently driving a display (kCGLRPOnline).
        bool isRemovable = false;         ///< True if the renderer is an external removable eGPU (kCGLRPRemovable).

        [[nodiscard]] auto operator<=>(Description const& rhs) const noexcept = default;
    };

    /// \name Life cycle
    ///@{
    /// Default constructs an empty adapter.
    Adapter() = default;

    /// Constructs an adapter from a populated description.
    explicit Adapter(Description description) noexcept;
    ///@}

    /// Access the CGL renderer ID (usable with kCGLPFARendererID).
    [[nodiscard]] auto id() const noexcept -> std::uint32_t { return mDescription.rendererId; }

    /// Access the adapter display name.
    [[nodiscard]] auto name() const noexcept -> std::string_view { return mDescription.name; }

    /// Access the hardware vendor.
    [[nodiscard]] auto vendor() const noexcept -> Vendor { return mDescription.vendor; }

    /// Access the raw OpenGL vendor string (GL_VENDOR).
    [[nodiscard]] auto vendorName() const noexcept -> std::string_view { return mDescription.vendorName; }

    /// Access the raw OpenGL version string (GL_VERSION).
    [[nodiscard]] auto version() const noexcept -> std::string_view { return mDescription.version; }

    /// Access the 64-bit IOKit registry ID for the underlying GPU (0 for software renderers).
    [[nodiscard]] auto registryId() const noexcept -> std::uint64_t { return mDescription.registryId; }

    /// Get the total video memory size in bytes.
    [[nodiscard]] auto memory() const noexcept -> std::uint64_t { return mDescription.memory; }

    /// Get the video memory size available for textures in bytes.
    [[nodiscard]] auto textureMemory() const noexcept -> std::uint64_t { return mDescription.textureMemory; }

    /// Get the CGL display mask supported by this renderer.
    [[nodiscard]] auto displayMask() const noexcept -> std::uint32_t { return mDescription.displayMask; }

    /// Get the maximum supported major OpenGL version reported by CGL.
    [[nodiscard]] auto majorGLVersion() const noexcept -> std::uint32_t { return mDescription.majorGLVersion; }

    /// Check if this renderer is hardware accelerated.
    [[nodiscard]] auto isAccelerated() const noexcept -> bool { return mDescription.isAccelerated; }

    /// Check if this renderer is currently online (driving at least one display).
    [[nodiscard]] auto isOnline() const noexcept -> bool { return mDescription.isOnline; }

    /// Check if this renderer is an external removable GPU (eGPU).
    [[nodiscard]] auto isRemovable() const noexcept -> bool { return mDescription.isRemovable; }

    /// Query available video modes supported on the specified monitor.
    [[nodiscard]] auto getVideoModes(Monitor const& monitor) const -> std::vector<VideoMode>;

    /// Compare two adapter objects.
    [[nodiscard]] auto operator<=>(Adapter const& rhs) const noexcept = default;

private:
    Description mDescription;
};

using AdapterList = std::vector<Adapter>;

/// Enumerate all available Apple OpenGL (CGL) graphic adapters on the system.
/// \return A generator yielding detected AGL adapters.
[[nodiscard]] auto enumerateAdapters() -> concurrency::Generator<Adapter>;

} // namespace morpheus::gfx::gl4::agl
