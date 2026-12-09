#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/core/conformance/format.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace morpheus::gfx::gl4::xgl
{

/// OpenGL context profile selection for GLX_ARB_create_context_profile.
enum class Profile : std::uint8_t
{
    Core,
    Compatibility,
};

/// OpenGL context creation attributes passed to glXCreateContextAttribsARB.
struct ContextAttributes
{
    std::int32_t majorVersion = 4;   ///< Requested OpenGL major version.
    std::int32_t minorVersion = 0;   ///< Requested OpenGL minor version.
    Profile profile = Profile::Core; ///< Requested OpenGL profile mask.
    bool forwardCompatible = false;  ///< Request a forward-compatible context (GL 3.0+).
    bool debug = false;              ///< Request a debug context.
};

namespace detail
{

// Standard Khronos GLX_ARB_create_context, GLX_ARB_create_context_profile, and GLX_EXT_swap_control token values.
// Verified against <GL/glxext.h> via static_assert in xgl/context.cpp.
inline constexpr int kContextMajorVersionArb = 0x2091;
inline constexpr int kContextMinorVersionArb = 0x2092;
inline constexpr int kContextFlagsArb = 0x2094;
inline constexpr int kContextDebugBitArb = 0x00000001;
inline constexpr int kContextForwardCompatibleBitArb = 0x00000002;
inline constexpr int kContextProfileMaskArb = 0x9126;
inline constexpr int kContextCoreProfileBitArb = 0x00000001;
inline constexpr int kContextCompatibilityProfileBitArb = 0x00000002;
inline constexpr unsigned int kSwapIntervalExt = 0x20F1u;

/// Checks whether a space-delimited GLX extension string contains an exact extension token.
[[nodiscard]] constexpr auto hasExtension(std::string_view const extensions, std::string_view const target) noexcept -> bool
{
    if (target.empty() || target.find(' ') != std::string_view::npos)
    {
        return false;
    }

    std::size_t pos = 0u;
    while (pos < extensions.size())
    {
        while (pos < extensions.size() && extensions[pos] == ' ')
        {
            ++pos;
        }
        if (pos >= extensions.size())
        {
            break;
        }

        auto const end = extensions.find(' ', pos);
        auto const token = extensions.substr(pos, end == std::string_view::npos ? extensions.size() - pos : end - pos);
        if (token == target)
        {
            return true;
        }
        if (end == std::string_view::npos)
        {
            break;
        }
        pos = end + 1u;
    }
    return false;
}

/// Checks whether an X11 request serial falls at or after \p startSerial using modular unsigned wrap-around arithmetic.
[[nodiscard]] constexpr auto isSerialAtOrAfter(unsigned long const eventSerial, unsigned long const startSerial) noexcept -> bool
{
    return static_cast<long>(eventSerial - startSerial) >= 0;
}

/// Checks whether legacy glXCreateNewContext (without GLX_ARB_create_context) can honour the requested attributes.
/// \details
///     Legacy glXCreateNewContext cannot specify or guarantee an OpenGL version above 1.0, profiles, or flags.
[[nodiscard]] constexpr auto canUseLegacyContextCreation(ContextAttributes const& attributes) noexcept -> bool
{
    return attributes.majorVersion == 1 && attributes.minorVersion == 0 && !attributes.forwardCompatible && !attributes.debug;
}

/// Validates and normalises a GLX FBConfig key-value attribute list so that it is terminated by None (0).
/// \details
///     Every GLX FBConfig attribute is a (key, value) pair, so a terminated list has odd length ending in 0 and
///     an unterminated list has even length (whose last value may itself be 0, e.g. GLX_ALPHA_SIZE, 0).
///     An early None (0) in any key position before the final terminator is rejected so trailing attributes
///     are never silently ignored by GLX.
[[nodiscard]] inline auto normaliseFBConfigAttributes(std::span<int const> const attributes) -> conf::exp::expected<std::vector<int>, std::string>
{
    if (attributes.empty() || (attributes.size() == 1u && attributes.front() == 0))
    {
        return conf::exp::unexpected(std::string{"Failed to choose GLX framebuffer configuration: attribute list is empty"});
    }

    if ((attributes.size() % 2u) == 1u && attributes.back() != 0)
    {
        return conf::exp::unexpected(
            std::string{"Failed to choose GLX framebuffer configuration: attribute list has an odd number of elements without a trailing None terminator"});
    }

    std::size_t const pairCount = attributes.size() / 2u;
    for (std::size_t pairIndex = 0u; pairIndex < pairCount; ++pairIndex)
    {
        if (attributes[pairIndex * 2u] == 0)
        {
            return conf::exp::unexpected(
                std::string{"Failed to choose GLX framebuffer configuration: attribute list contains an early None terminator before the end of the list"});
        }
    }

    if ((attributes.size() % 2u) == 1u)
    {
        return std::vector<int>(attributes.begin(), attributes.end());
    }

    std::vector<int> terminated;
    terminated.reserve(attributes.size() + 1u);
    terminated.assign(attributes.begin(), attributes.end());
    terminated.push_back(0);
    return terminated;
}

/// Validates OpenGL context creation attributes and builds the None-terminated attribute list for glXCreateContextAttribsARB.
[[nodiscard]] inline auto buildContextAttributes(ContextAttributes const& attributes, bool const supportsProfileMask)
    -> conf::exp::expected<std::vector<int>, std::string>
{
    if (attributes.majorVersion < 1 || attributes.minorVersion < 0)
    {
        return conf::exp::unexpected(conf::fmt::format("Invalid OpenGL context version {}.{}", attributes.majorVersion, attributes.minorVersion));
    }

    if (attributes.forwardCompatible && attributes.majorVersion < 3)
    {
        return conf::exp::unexpected(conf::fmt::format(
            "Forward-compatible OpenGL contexts require version 3.0 or higher (requested {}.{})", attributes.majorVersion, attributes.minorVersion));
    }

    std::vector<int> result;
    result.reserve(9u);
    result.push_back(kContextMajorVersionArb);
    result.push_back(attributes.majorVersion);
    result.push_back(kContextMinorVersionArb);
    result.push_back(attributes.minorVersion);

    bool const versionSupportsProfiles = attributes.majorVersion > 3 || (attributes.majorVersion == 3 && attributes.minorVersion >= 2);
    if (supportsProfileMask && versionSupportsProfiles)
    {
        result.push_back(kContextProfileMaskArb);
        result.push_back(attributes.profile == Profile::Compatibility ? kContextCompatibilityProfileBitArb : kContextCoreProfileBitArb);
    }

    int flags = 0;
    if (attributes.forwardCompatible)
    {
        flags |= kContextForwardCompatibleBitArb;
    }
    if (attributes.debug)
    {
        flags |= kContextDebugBitArb;
    }
    if (flags != 0)
    {
        result.push_back(kContextFlagsArb);
        result.push_back(flags);
    }

    result.push_back(0);
    return result;
}

} // namespace detail

} // namespace morpheus::gfx::gl4::xgl
