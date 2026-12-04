#pragma once

#include <morpheus/core/conformance/format.hpp>

#include <compare>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace morpheus::gfx
{

/// \class Monitor
///     Describes an available monitor on the system.
///
class Monitor
{
public:
    using Pixels = std::uint32_t;
    using PixelDiff = std::int32_t;

    /// \name Life cycle
    ///@{
    /// Default construction an empty adapter.
    explicit Monitor() noexcept = default;

    /// Constructs an adapter from name and id.
    explicit Monitor(
        std::string_view const name, PixelDiff const x, PixelDiff const y, Pixels const width, Pixels const height, bool const primary = false) noexcept
        : mName(name)
        , mX(x)
        , mY(y)
        , mWidth(width)
        , mHeight(height)
        , mPrimary(primary)
    {}
    ///@}

    /// Access the adapter name.
    [[nodiscard]] auto const& name() const noexcept { return mName; }

    /// The width in pixels of the render target.
    [[nodiscard]] Pixels width() const noexcept { return mWidth; }

    /// The height in pixels of the render target.
    [[nodiscard]] Pixels height() const noexcept { return mHeight; }

    /// Left origin of the monitor in pixels, relative to the global virtual screen coordinate space.
    [[nodiscard]] PixelDiff startX() const noexcept { return mX; }

    /// Top origin of the monitor in pixels, relative to the global virtual screen coordinate space.
    [[nodiscard]] PixelDiff startY() const noexcept { return mY; }

    /// Is this the primary monitor?
    [[nodiscard]] bool primary() const noexcept { return mPrimary; }

#if defined(__cpp_lib_three_way_comparison) && (__cpp_lib_three_way_comparison >= 201907L)
    /// Compare two adapter objects.
    [[nodiscard]] auto operator<=>(Monitor const& rhs) const noexcept = default;
#else
    /// Compare two adapter objects.
    [[nodiscard]] auto operator<=>(Monitor const& rhs) const noexcept
    {
        return std::tie(mName, mX, mY, mWidth, mHeight, mPrimary) <=> std::tie(rhs.mName, rhs.mX, rhs.mY, rhs.mWidth, rhs.mHeight, rhs.mPrimary);
    }

    [[nodiscard]] bool operator==(Monitor const& rhs) const noexcept
    {
        return std::tie(mName, mX, mY, mWidth, mHeight, mPrimary) == std::tie(rhs.mName, rhs.mX, rhs.mY, rhs.mWidth, rhs.mHeight, rhs.mPrimary);
    }
#endif

private:
    /// \name Data Members
    ///@{
    std::string mName;     //!< The name of the monitor
    PixelDiff mX = 0;      //!< Left origin of the monitor in pixels, relative to the global virtual screen coordinate space.
    PixelDiff mY = 0;      //!< Top origin of the monitor in pixels, relative to the global virtual screen coordinate space.
    Pixels mWidth = 0;     //!< The width in pixels of the screen
    Pixels mHeight = 0;    //!< The height in pixels of the screen
    bool mPrimary = false; //!< Is this the primary monitor?
    ///@}
};

/// Enumerate all active monitors detected by the host operating system.
[[nodiscard]] auto enumerateMonitors() -> std::vector<Monitor>;

} // namespace morpheus::gfx

template <>
struct morpheus::conf::fmt::formatter<morpheus::gfx::Monitor>
{
    bool humanReadable = false;

    template <typename Context>
    constexpr auto parse(Context& context)
    {
        auto it = context.begin();
        auto const end = context.end();
        if (it == end || *it == '}')
        {
            return it;
        }
        if (*it == 'h')
        {
            humanReadable = true;
            ++it;
        }
        if (it != end && *it != '}')
        {
            throw morpheus::conf::fmt::format_error("Invalid format specifier for Monitor (expected empty or 'h')");
        }
        return it;
    }

    template <typename Context>
    constexpr auto format(morpheus::gfx::Monitor const& value, Context& context) const
    {
        if (humanReadable)
        {
            return morpheus::conf::fmt::format_to(
                context.out(), "{} ({}x{}{})", value.name(), value.width(), value.height(), value.primary() ? ", primary" : "");
        }

        return morpheus::conf::fmt::format_to(context.out(),
                                              "{{name={},{{x={},y={}}},{{width={},height={}}},primary={}}}",
                                              value.name(),
                                              value.startX(),
                                              value.startY(),
                                              value.width(),
                                              value.height(),
                                              value.primary());
    }
};
