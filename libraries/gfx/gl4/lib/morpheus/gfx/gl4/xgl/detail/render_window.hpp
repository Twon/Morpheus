#pragma once

#include <morpheus/gfx/gl4/xgl/context.hpp>
#include <morpheus/gfx/platform/render_window.hpp>

#include <cstdint>
#include <vector>

namespace morpheus::gfx::gl4::xgl::detail
{

// Standard Khronos GLX 1.3/1.4 framebuffer configuration token values.
// Verified against <GL/glx.h> via static_assert in xgl/render_window.cpp.
inline constexpr int kGlxDoublebuffer = 5;
inline constexpr int kGlxRedSize = 8;
inline constexpr int kGlxGreenSize = 9;
inline constexpr int kGlxBlueSize = 10;
inline constexpr int kGlxAlphaSize = 11;
inline constexpr int kGlxDepthSize = 12;
inline constexpr int kGlxStencilSize = 13;
inline constexpr int kGlxXVisualType = 0x22;
inline constexpr int kGlxTrueColor = 0x8002;
inline constexpr int kGlxDrawableType = 0x8010;
inline constexpr int kGlxRenderType = 0x8011;
inline constexpr int kGlxXRenderable = 0x8012;
inline constexpr int kGlxWindowBit = 0x00000001;
inline constexpr int kGlxRgbaBit = 0x00000001;
inline constexpr int kGlxSampleBuffers = 0x186A0;
inline constexpr int kGlxSamples = 0x186A1;
inline constexpr int kGlxTrue = 1;
inline constexpr int kGlxNone = 0;

/// \struct FBConfigOptions
///     Options controlling the GLX framebuffer configuration attributes built for an XGL render window.
struct FBConfigOptions
{
    std::uint16_t colourDepth = 32u; ///< Requested colour depth in bits per pixel (16 -> RGB565, 24/32/0 -> RGB888).
    std::uint8_t alphaBits = 0u;     ///< Minimum alpha channel bit depth (0 omits GLX_ALPHA_SIZE so 24-bit X11 visuals remain compatible).
    std::uint8_t depthBits = 24u;    ///< Minimum depth buffer bit depth (0 to omit).
    std::uint8_t stencilBits = 8u;   ///< Minimum stencil buffer bit depth (0 to omit).
    std::uint8_t samples = 0u;       ///< MSAA sample count (0 or 1 disables multisampling).
    bool doubleBuffer = true;        ///< Request double-buffered drawable.
};

/// Build a None-terminated GLX FBConfig attribute list from surface options.
[[nodiscard]] inline auto buildFBConfigAttributes(FBConfigOptions const& options) -> std::vector<Context::PixelFormatAttribute>
{
    std::vector<Context::PixelFormatAttribute> attributes;
    attributes.reserve(27u);

    attributes.push_back(kGlxXRenderable);
    attributes.push_back(kGlxTrue);
    attributes.push_back(kGlxDrawableType);
    attributes.push_back(kGlxWindowBit);
    attributes.push_back(kGlxRenderType);
    attributes.push_back(kGlxRgbaBit);
    attributes.push_back(kGlxXVisualType);
    attributes.push_back(kGlxTrueColor);

    int redBits = 8;
    int greenBits = 8;
    int blueBits = 8;
    if (options.colourDepth > 0u && options.colourDepth <= 16u)
    {
        redBits = 5;
        greenBits = options.colourDepth >= 16u ? 6 : 5;
        blueBits = 5;
    }

    attributes.push_back(kGlxRedSize);
    attributes.push_back(redBits);
    attributes.push_back(kGlxGreenSize);
    attributes.push_back(greenBits);
    attributes.push_back(kGlxBlueSize);
    attributes.push_back(blueBits);

    if (options.alphaBits > 0u)
    {
        attributes.push_back(kGlxAlphaSize);
        attributes.push_back(static_cast<Context::PixelFormatAttribute>(options.alphaBits));
    }

    if (options.depthBits > 0u)
    {
        attributes.push_back(kGlxDepthSize);
        attributes.push_back(static_cast<Context::PixelFormatAttribute>(options.depthBits));
    }

    if (options.stencilBits > 0u)
    {
        attributes.push_back(kGlxStencilSize);
        attributes.push_back(static_cast<Context::PixelFormatAttribute>(options.stencilBits));
    }

    if (options.doubleBuffer)
    {
        attributes.push_back(kGlxDoublebuffer);
        attributes.push_back(kGlxTrue);
    }

    if (options.samples > 1u)
    {
        attributes.push_back(kGlxSampleBuffers);
        attributes.push_back(1);
        attributes.push_back(kGlxSamples);
        attributes.push_back(static_cast<Context::PixelFormatAttribute>(options.samples));
    }

    attributes.push_back(kGlxNone);
    return attributes;
}

/// Build default GLX FBConfig attributes from a platform WindowConfig.
[[nodiscard]] inline auto buildFBConfigAttributes(gfx::WindowConfig const& config) -> std::vector<Context::PixelFormatAttribute>
{
    return buildFBConfigAttributes(FBConfigOptions{.colourDepth = config.colourDepth});
}

} // namespace morpheus::gfx::gl4::xgl::detail
