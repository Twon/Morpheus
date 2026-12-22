#include <morpheus/gfx/gl4/agl/adapter.hpp>
#include <morpheus/gfx/gl4/agl/context.hpp>
#include <morpheus/gfx/gl4/agl/detail/adapter.hpp>
#include <morpheus/gfx/gl4/prerequisites.hpp>

#include <fn/optional.hpp>

#include <array>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

namespace morpheus::gfx::gl4::agl
{

namespace
{

// LCOV_EXCL_START
// Requires an active OpenGL context from a live macOS CGL renderer.
[[nodiscard]] auto getGlString(gl::GLenum const name) -> std::string
{
    auto const* const value = gl::glGetString(name);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    return value != nullptr ? std::string{reinterpret_cast<char const*>(value)} : std::string{};
}

[[nodiscard]] auto createProbeContext(std::uint32_t const rendererId) -> Context::Expected
{
    auto const rendererAttr = static_cast<Context::PixelFormatAttribute>(rendererId);

    std::array<Context::PixelFormatAttribute, 7> const gl4Attributes{
        kCGLPFAOpenGLProfile,
        kCGLOGLPVersion_GL4_Core,
        kCGLPFARendererID,
        rendererAttr,
        kCGLPFAAllowOfflineRenderers,
        kCGLPFAAllRenderers,
        0,
    };
    if (auto context = Context::create(gl4Attributes))
    {
        return context;
    }

    std::array<Context::PixelFormatAttribute, 7> const gl3Attributes{
        kCGLPFAOpenGLProfile,
        kCGLOGLPVersion_3_2_Core,
        kCGLPFARendererID,
        rendererAttr,
        kCGLPFAAllowOfflineRenderers,
        kCGLPFAAllRenderers,
        0,
    };
    if (auto context = Context::create(gl3Attributes))
    {
        return context;
    }

    std::array<Context::PixelFormatAttribute, 5> const legacyAttributes{
        kCGLPFARendererID,
        rendererAttr,
        kCGLPFAAllowOfflineRenderers,
        kCGLPFAAllRenderers,
        0,
    };
    return Context::create(legacyAttributes);
}
// LCOV_EXCL_STOP

} // namespace

namespace detail
{

static_assert(std::is_same_v<std::int32_t, ::GLint>);
static_assert(std::is_same_v<std::uint32_t, ::GLuint>);
static_assert(kRendererErrorSuccess == kCGLNoError);
static_assert(std::is_pointer_v<CGLRendererInfoObj>);

// LCOV_EXCL_START
auto SystemCglRendererApi::queryRendererInfo(std::uint32_t const displayMask,
                                             RendererInfoHandle* const rendererInfo,
                                             std::int32_t* const rendererCount) noexcept -> RendererError
{
    CGLRendererInfoObj info = nullptr;
    ::GLint count = 0;
    CGLError const error = ::CGLQueryRendererInfo(displayMask, &info, &count);
    if (rendererInfo != nullptr)
    {
        *rendererInfo = info;
    }
    if (rendererCount != nullptr)
    {
        *rendererCount = count;
    }
    return static_cast<RendererError>(error);
}

auto SystemCglRendererApi::destroyRendererInfo(RendererInfoHandle info) noexcept -> RendererError
{
    if (info == nullptr)
    {
        return kRendererErrorSuccess;
    }
    return static_cast<RendererError>(::CGLDestroyRendererInfo(static_cast<CGLRendererInfoObj>(info)));
}

auto SystemCglRendererApi::describeRenderer(RendererInfoHandle info,
                                            std::int32_t const rendererIndex,
                                            std::int32_t const property,
                                            std::int32_t* const value) noexcept -> RendererError
{
    return static_cast<RendererError>(
        ::CGLDescribeRenderer(static_cast<CGLRendererInfoObj>(info), rendererIndex, static_cast<CGLRendererProperty>(property), value));
}

auto SystemCglRendererApi::queryRendererStrings(std::uint32_t const rendererId) -> fn::optional<RendererStrings>
{
    auto probeContext = createProbeContext(rendererId);
    if (!probeContext)
    {
        return std::nullopt;
    }

    auto previousContext = probeContext.value().enable();
    if (!previousContext)
    {
        return std::nullopt;
    }

    RendererStrings strings{
        .vendor = getGlString(static_cast<gl::GLenum>(GL_VENDOR)),
        .renderer = getGlString(static_cast<gl::GLenum>(GL_RENDERER)),
        .version = getGlString(static_cast<gl::GLenum>(GL_VERSION)),
    };

    [[maybe_unused]] auto const restored = previousContext.value().enable();
    return strings;
}
// LCOV_EXCL_STOP

} // namespace detail

Adapter::Adapter(Description description) noexcept
    : mDescription(std::move(description))
{}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
auto Adapter::getVideoModes(Monitor const& monitor) const -> std::vector<VideoMode>
{
    return gfx::enumerateVideoModes(monitor);
}

auto enumerateAdapters() -> concurrency::Generator<Adapter>
{
    // LCOV_EXCL_START
    static constexpr detail::SystemCglRendererApi api{};
    return detail::enumerateAdapters(api);
    // LCOV_EXCL_STOP
}

} // namespace morpheus::gfx::gl4::agl
