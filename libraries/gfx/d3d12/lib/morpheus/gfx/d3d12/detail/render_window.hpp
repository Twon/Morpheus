#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/core/conformance/format.hpp>
#include <morpheus/gfx/d3d12/prerequisites.hpp>
#include <morpheus/gfx/platform/render_window.hpp>

#include <algorithm>
#include <compare>
#include <cstdint>
#include <string>

namespace morpheus::gfx::d3d12::detail
{

inline constexpr std::uint32_t kMinSwapChainBufferCount = 2u;
inline constexpr std::uint32_t kMaxSwapChainBufferCount = DXGI_MAX_SWAP_CHAIN_BUFFERS;

/// \struct SwapChainOptions
///     Options controlling the DXGI flip-model swap chain created for a DirectX 12 render window.
struct SwapChainOptions
{
    std::uint32_t bufferCount = 2u;                              ///< Number of swap chain buffers (must be in [2, DXGI_MAX_SWAP_CHAIN_BUFFERS]).
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;                    ///< Explicit back buffer format (DXGI_FORMAT_UNKNOWN derives from WindowConfig::colourDepth).
    DXGI_SCALING scaling = DXGI_SCALING_STRETCH;                 ///< Swap chain scaling mode when back buffer and window sizes differ.
    DXGI_SWAP_EFFECT swapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; ///< Flip-model presentation swap effect (FLIP_DISCARD or FLIP_SEQUENTIAL).
    DXGI_ALPHA_MODE alphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;     ///< Alpha blending behaviour of the swap chain back buffer.
    bool vsync = true;                                           ///< Enable vertical synchronisation on present.
    bool allowTearing = true;                                    ///< Request DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING when supported by the DXGI factory.
};

/// \struct PresentParameters
///     Resolved sync interval and DXGI_PRESENT flags for an IDXGISwapChain::Present call.
struct PresentParameters
{
    UINT syncInterval = 1u;
    UINT flags = 0u;

    [[nodiscard]] constexpr auto operator<=>(PresentParameters const&) const noexcept = default;
};

/// Select the DXGI swap chain back buffer format from the window colour depth and any explicit override.
[[nodiscard]] constexpr auto selectBackBufferFormat(std::uint16_t const colourDepth, DXGI_FORMAT const requestedFormat = DXGI_FORMAT_UNKNOWN) noexcept
    -> DXGI_FORMAT
{
    if (requestedFormat != DXGI_FORMAT_UNKNOWN)
    {
        return requestedFormat;
    }
    if (colourDepth == 64u)
    {
        return DXGI_FORMAT_R16G16B16A16_FLOAT;
    }
    if (colourDepth == 30u)
    {
        return DXGI_FORMAT_R10G10B10A2_UNORM;
    }
    return DXGI_FORMAT_R8G8B8A8_UNORM;
}

/// Returns true if \p format is supported by DXGI flip-model swap chains on DirectX 12.
[[nodiscard]] constexpr auto isSupportedFlipModelFormat(DXGI_FORMAT const format) noexcept -> bool
{
    switch (format)
    {
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R10G10B10A2_UNORM:
        return true;
    default:
        return false;
    }
}

/// Returns true if \p swapEffect is a flip-model swap effect supported by DirectX 12.
[[nodiscard]] constexpr auto isSupportedFlipSwapEffect(DXGI_SWAP_EFFECT const swapEffect) noexcept -> bool
{
    return swapEffect == DXGI_SWAP_EFFECT_FLIP_DISCARD || swapEffect == DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
}

/// Validate swap chain options and construct a DXGI_SWAP_CHAIN_DESC1 for DirectX 12 presentation.
[[nodiscard]] inline auto buildSwapChainDesc(std::uint32_t const width,
                                             std::uint32_t const height,
                                             gfx::WindowConfig const& config,
                                             SwapChainOptions const& options,
                                             bool const tearingSupported) -> conf::exp::expected<DXGI_SWAP_CHAIN_DESC1, std::string>
{
    if (options.bufferCount < kMinSwapChainBufferCount || options.bufferCount > kMaxSwapChainBufferCount)
    {
        return conf::exp::unexpected(conf::fmt::format(
            "Invalid D3D12 swap chain buffer count {}: must be between {} and {}.", options.bufferCount, kMinSwapChainBufferCount, kMaxSwapChainBufferCount));
    }

    if (!isSupportedFlipSwapEffect(options.swapEffect))
    {
        return conf::exp::unexpected(
            std::string{"Invalid D3D12 swap effect: DirectX 12 requires DXGI_SWAP_EFFECT_FLIP_DISCARD or DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL."});
    }

    DXGI_FORMAT const resolvedFormat = selectBackBufferFormat(config.colourDepth, options.format);
    if (!isSupportedFlipModelFormat(resolvedFormat))
    {
        return conf::exp::unexpected(conf::fmt::format("Unsupported DXGI flip-model swap chain format ({}).", static_cast<int>(resolvedFormat)));
    }

    UINT const swapChainFlags = (options.allowTearing && tearingSupported) ? static_cast<UINT>(DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING) : 0u;

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = std::max<UINT>(static_cast<UINT>(width), 1u);
    desc.Height = std::max<UINT>(static_cast<UINT>(height), 1u);
    desc.Format = resolvedFormat;
    desc.Stereo = FALSE;
    desc.SampleDesc = DXGI_SAMPLE_DESC{1u, 0u};
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = static_cast<UINT>(options.bufferCount);
    desc.Scaling = options.scaling;
    desc.SwapEffect = options.swapEffect;
    desc.AlphaMode = options.alphaMode;
    desc.Flags = swapChainFlags;
    return desc;
}

/// Compute the DXGI Present sync interval and flags while enforcing DXGI_PRESENT_ALLOW_TEARING preconditions.
[[nodiscard]] constexpr auto calculatePresentParameters(bool const vsync, bool const allowTearing, bool const isFullscreen) noexcept -> PresentParameters
{
    if (vsync)
    {
        return PresentParameters{1u, 0u};
    }

    UINT const flags = (allowTearing && !isFullscreen) ? static_cast<UINT>(DXGI_PRESENT_ALLOW_TEARING) : 0u;
    return PresentParameters{0u, flags};
}

} // namespace morpheus::gfx::d3d12::detail
