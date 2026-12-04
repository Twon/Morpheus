#pragma once

#include <morpheus/gfx/platform/monitor.hpp>

#include <compare>
#include <cstdint>
#include <tuple>
#include <vector>

namespace morpheus::gfx
{

/// \class VideoMode
///     A video mode describes a mode of available settings for an graphics adapter.
///
class VideoMode
{
public:
    /// \name Life cycle
    ///@{
    constexpr VideoMode() noexcept = default;

    /*! Constructs a video mode with the specified parameters.
        \param[in] width
             The width in pixels of the video mode.
        \param[in] height
             The height in pixels of the video mode.
        \param[in] colourDepth
             The colour depth of the pixels of the render target.
        \param[in] refreshRate
             The refresh rate of the video mode.
     */
    constexpr VideoMode(std::uint16_t const width, std::uint16_t const height, std::uint16_t const colourDepth, std::uint16_t const refreshRate) noexcept
        : mWidth(width)
        , mHeight(height)
        , mColourDepth(colourDepth)
        , mRefreshRate(refreshRate)
    {}
    ///@}

    /// The width in pixels of the render target.
    [[nodiscard]] constexpr auto width() const noexcept { return mWidth; }

    /// The height in pixels of the render target.
    [[nodiscard]] constexpr auto height() const noexcept { return mHeight; }

    /// The colour depth of the pixels of the render target.
    [[nodiscard]] constexpr auto colourDepth() const noexcept { return mColourDepth; }

    /// The colour depth of the pixels of the render target.
    [[nodiscard]] constexpr auto refreshRate() const noexcept { return mRefreshRate; }

#if defined(__cpp_lib_three_way_comparison) && (__cpp_lib_three_way_comparison >= 201907L)
    /// The three-way operator provides strong ordering of types.
    [[nodiscard]] constexpr auto operator<=>(VideoMode const& rhs) const noexcept -> std::strong_ordering = default;
#else
    /// Compare two adapter objects.
    [[nodiscard]] auto operator<=>(VideoMode const& rhs) const noexcept
    {
        return std::tie(mWidth, mHeight, mColourDepth, mRefreshRate) <=> std::tie(rhs.mWidth, rhs.mHeight, rhs.mColourDepth, rhs.mRefreshRate);
    }

    [[nodiscard]] bool operator==(VideoMode const& rhs) const noexcept
    {
        return std::tie(mWidth, mHeight, mColourDepth, mRefreshRate) == std::tie(rhs.mWidth, rhs.mHeight, rhs.mColourDepth, rhs.mRefreshRate);
    }
#endif

private:
    /// \name Data Members
    ///@{
    /// The width in pixels of the video mode.
    std::uint16_t mWidth = 0;
    /// The height in pixels of the video mode.
    std::uint16_t mHeight = 0;
    /// The colour depth of the pixels of the video mode.
    std::uint16_t mColourDepth = 0;
    /// The refresh rate of the video mode.
    std::uint16_t mRefreshRate = 0;
    ///@}
};

/// Enumerate all unique display video modes supported by the specified monitor.
[[nodiscard]] auto enumerateVideoModes(Monitor const& monitor) -> std::vector<VideoMode>;

} // namespace morpheus::gfx
