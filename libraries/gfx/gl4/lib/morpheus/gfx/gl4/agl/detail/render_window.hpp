#pragma once

#include <morpheus/gfx/gl4/agl/context.hpp>
#include <morpheus/gfx/platform/render_window.hpp>

#include <fn/optional.hpp>

#include <cstdint>
#include <vector>

namespace morpheus::gfx::gl4::agl::detail
{

/// \struct PixelFormatOptions
///     Options controlling the CGL pixel format attributes built for an AGL render window.
struct PixelFormatOptions
{
    std::uint16_t colourDepth = 32u;         ///< Requested colour depth in bits per pixel.
    std::uint8_t depthBits = 24u;            ///< Depth buffer bit depth (0 to omit).
    std::uint8_t stencilBits = 8u;           ///< Stencil buffer bit depth (0 to omit).
    std::uint8_t samples = 0u;               ///< MSAA sample count (0 or 1 disables multisampling).
    bool doubleBuffer = true;                ///< Request double-buffered drawable.
    fn::optional<std::uint32_t> rendererId; ///< Optional CGL renderer ID (from agl::Adapter::id()).
};

/// Build a null-terminated CGL pixel format attribute list from surface pixel format options.
[[nodiscard]] inline auto buildPixelFormatAttributes(PixelFormatOptions const& options) -> std::vector<Context::PixelFormatAttribute>
{
    std::vector<Context::PixelFormatAttribute> attributes;
    attributes.reserve(18u);

    attributes.push_back(kCGLPFAOpenGLProfile);
    attributes.push_back(kCGLOGLPVersion_GL4_Core);

    auto const colorSize = static_cast<Context::PixelFormatAttribute>((options.colourDepth == 0u || options.colourDepth > 16u) ? 24u : options.colourDepth);
    attributes.push_back(kCGLPFAColorSize);
    attributes.push_back(colorSize);

    if (options.colourDepth >= 32u)
    {
        attributes.push_back(kCGLPFAAlphaSize);
        attributes.push_back(8);
    }

    if (options.depthBits > 0u)
    {
        attributes.push_back(kCGLPFADepthSize);
        attributes.push_back(static_cast<Context::PixelFormatAttribute>(options.depthBits));
    }

    if (options.stencilBits > 0u)
    {
        attributes.push_back(kCGLPFAStencilSize);
        attributes.push_back(static_cast<Context::PixelFormatAttribute>(options.stencilBits));
    }

    if (options.doubleBuffer)
    {
        attributes.push_back(kCGLPFADoubleBuffer);
    }

    if (options.samples > 1u)
    {
        attributes.push_back(kCGLPFAMultisample);
        attributes.push_back(kCGLPFASampleBuffers);
        attributes.push_back(1);
        attributes.push_back(kCGLPFASamples);
        attributes.push_back(static_cast<Context::PixelFormatAttribute>(options.samples));
    }

    if (options.rendererId.has_value())
    {
        attributes.push_back(kCGLPFARendererID);
        attributes.push_back(static_cast<Context::PixelFormatAttribute>(*options.rendererId));
    }

    attributes.push_back(0);
    return attributes;
}

/// Build default CGL pixel format attributes from a platform WindowConfig.
[[nodiscard]] inline auto buildPixelFormatAttributes(gfx::WindowConfig const& config) -> std::vector<Context::PixelFormatAttribute>
{
    return buildPixelFormatAttributes(PixelFormatOptions{.colourDepth = config.colourDepth});
}

} // namespace morpheus::gfx::gl4::agl::detail
