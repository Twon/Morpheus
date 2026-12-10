#include <morpheus/gfx/platform/render_target.hpp>

#include <utility>

namespace morpheus::gfx
{

RenderTarget::RenderTarget(std::uint16_t const width, std::uint16_t const height, std::uint16_t const colourDepth)
    : mWidth(width)
    , mHeight(height)
    , mColourDepth(colourDepth)
{}

RenderTarget::RenderTarget(RenderTarget&& rhs) noexcept
    : mWidth(std::exchange(rhs.mWidth, std::uint16_t{0u}))
    , mHeight(std::exchange(rhs.mHeight, std::uint16_t{0u}))
    , mColourDepth(std::exchange(rhs.mColourDepth, std::uint16_t{0u}))
{}

auto RenderTarget::operator=(RenderTarget&& rhs) noexcept -> RenderTarget&
{
    if (this != &rhs)
    {
        mWidth = std::exchange(rhs.mWidth, std::uint16_t{0u});
        mHeight = std::exchange(rhs.mHeight, std::uint16_t{0u});
        mColourDepth = std::exchange(rhs.mColourDepth, std::uint16_t{0u});
    }
    return *this;
}

} // namespace morpheus::gfx
