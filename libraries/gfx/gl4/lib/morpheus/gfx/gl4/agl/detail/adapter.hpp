#pragma once

#include <morpheus/core/concurrency/generator.hpp>
#include <morpheus/core/conformance/format.hpp>
#include <morpheus/gfx/gl4/agl/adapter.hpp>
#include <morpheus/gfx/gl4/prerequisites.hpp>

#include <fn/optional.hpp>

#include <algorithm>
#include <cctype>
#include <concepts>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace morpheus::gfx::gl4::agl::detail
{

using RendererInfoHandle = void*;
using RendererError = std::int32_t;
inline constexpr RendererError kRendererErrorSuccess = 0;
inline constexpr std::uint32_t kAllDisplaysMask = 0xFFFFFFFFu;
inline constexpr std::uint64_t kBytesPerMegabyte = 1024ULL * 1024ULL;

struct RendererStrings
{
    std::string vendor;
    std::string renderer;
    std::string version;
};

template <typename T>
concept CglRendererApi = requires(T const& api,
                                  std::uint32_t displayMask,
                                  RendererInfoHandle* rendererInfo,
                                  std::int32_t* rendererCount,
                                  RendererInfoHandle info,
                                  std::int32_t rendererIndex,
                                  std::int32_t property,
                                  std::int32_t* value,
                                  std::uint32_t rendererId) {
    { api.queryRendererInfo(displayMask, rendererInfo, rendererCount) } -> std::same_as<RendererError>;
    { api.destroyRendererInfo(info) } -> std::same_as<RendererError>;
    { api.describeRenderer(info, rendererIndex, property, value) } -> std::same_as<RendererError>;
    { api.queryRendererStrings(rendererId) } -> std::same_as<fn::optional<RendererStrings>>;
};

struct SystemCglRendererApi
{
    [[nodiscard]] static auto queryRendererInfo(std::uint32_t displayMask, RendererInfoHandle* rendererInfo, std::int32_t* rendererCount) noexcept
        -> RendererError;
    static auto destroyRendererInfo(RendererInfoHandle info) noexcept -> RendererError;
    [[nodiscard]] static auto describeRenderer(RendererInfoHandle info, std::int32_t rendererIndex, std::int32_t property, std::int32_t* value) noexcept
        -> RendererError;
    [[nodiscard]] static auto queryRendererStrings(std::uint32_t rendererId) -> fn::optional<RendererStrings>;
};

static_assert(CglRendererApi<SystemCglRendererApi>);

template <CglRendererApi Api = SystemCglRendererApi>
class RendererInfoGuard
{
public:
    explicit RendererInfoGuard(std::uint32_t const displayMask)
    requires std::same_as<Api, SystemCglRendererApi>
        : RendererInfoGuard(displayMask, defaultSystemApi())
    {}

    explicit RendererInfoGuard(std::uint32_t const displayMask, Api const& api)
        : mApi(&api)
    {
        RendererInfoHandle info = nullptr;
        std::int32_t count = 0;
        if (api.queryRendererInfo(displayMask, &info, &count) == kRendererErrorSuccess && info != nullptr)
        {
            mInfo = info;
            mCount = count > 0 ? count : 0;
        }
    }

    RendererInfoGuard(std::uint32_t, Api const&&) = delete;

    RendererInfoGuard(RendererInfoGuard const&) = delete;
    auto operator=(RendererInfoGuard const&) -> RendererInfoGuard& = delete;

    RendererInfoGuard(RendererInfoGuard&& other) noexcept
        : mApi(other.mApi)
        , mInfo(std::exchange(other.mInfo, nullptr))
        , mCount(std::exchange(other.mCount, 0))
    {}

    auto operator=(RendererInfoGuard&& other) noexcept -> RendererInfoGuard&
    {
        if (this != &other)
        {
            reset();
            mApi = other.mApi;
            mInfo = std::exchange(other.mInfo, nullptr);
            mCount = std::exchange(other.mCount, 0);
        }
        return *this;
    }

    ~RendererInfoGuard() noexcept { reset(); }

    [[nodiscard]] auto handle() const noexcept -> RendererInfoHandle { return mInfo; }

    [[nodiscard]] auto count() const noexcept -> std::int32_t { return mCount; }

    [[nodiscard]] auto empty() const noexcept -> bool { return mInfo == nullptr || mCount <= 0; }

private:
    static auto defaultSystemApi() noexcept -> SystemCglRendererApi const&
    {
        static constexpr SystemCglRendererApi api{};
        return api;
    }

    void reset() noexcept
    {
        if (mInfo != nullptr && mApi != nullptr)
        {
            (void)mApi->destroyRendererInfo(mInfo);
            mInfo = nullptr;
            mCount = 0;
        }
    }

    Api const* mApi = nullptr;
    RendererInfoHandle mInfo = nullptr;
    std::int32_t mCount = 0;
};

template <CglRendererApi Api>
RendererInfoGuard(std::uint32_t, Api const&) -> RendererInfoGuard<Api>;

[[nodiscard]] inline auto containsWordCaseInsensitive(std::string_view const haystack, std::string_view const word) noexcept -> bool
{
    if (word.empty() || word.size() > haystack.size())
    {
        return false;
    }

    auto const isAlphaNum = [](char const ch) noexcept { return std::isalnum(static_cast<unsigned char>(ch)) != 0; };
    auto const eqChar = [](char const a, char const b) noexcept
    { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); };

    auto searchBegin = haystack.begin();
    while (searchBegin != haystack.end())
    {
        auto const it = std::search(searchBegin, haystack.end(), word.begin(), word.end(), eqChar);
        if (it == haystack.end())
        {
            return false;
        }

        bool const leftBoundary = (it == haystack.begin()) || !isAlphaNum(*(it - 1));
        auto const matchEnd = it + static_cast<std::ptrdiff_t>(word.size());
        bool const rightBoundary = (matchEnd == haystack.end()) || !isAlphaNum(*matchEnd);
        if (leftBoundary && rightBoundary)
        {
            return true;
        }

        searchBegin = it + 1;
    }
    return false;
}

[[nodiscard]] inline auto vendorFromRendererId(std::uint32_t const rendererId) noexcept -> Vendor
{
    std::uint32_t const family = (rendererId & static_cast<std::uint32_t>(kCGLRendererIDMatchingMask)) & 0x00FFF000u;
    switch (family)
    {
    case 0x00020000u:
    case 0x00027000u:
        return Vendor::Apple;
    case 0x00021000u:
        return Vendor::AmdAti;
    case 0x00022000u:
        return Vendor::NVidia;
    case 0x00024000u:
        return Vendor::Intel;
    default:
        return Vendor::Unknown;
    }
}

[[nodiscard]] inline auto vendorFromRendererInfo(std::string_view const glVendor, std::uint32_t const rendererId) noexcept -> Vendor
{
    if (containsWordCaseInsensitive(glVendor, "apple"))
    {
        return Vendor::Apple;
    }
    if (containsWordCaseInsensitive(glVendor, "amd") || containsWordCaseInsensitive(glVendor, "ati") ||
        containsWordCaseInsensitive(glVendor, "advanced micro devices"))
    {
        return Vendor::AmdAti;
    }
    if (containsWordCaseInsensitive(glVendor, "nvidia"))
    {
        return Vendor::NVidia;
    }
    if (containsWordCaseInsensitive(glVendor, "intel"))
    {
        return Vendor::Intel;
    }
    return vendorFromRendererId(rendererId);
}

[[nodiscard]] inline auto fallbackNameFromRendererId(std::uint32_t const rendererId) -> std::string
{
    std::uint32_t const masked = rendererId & static_cast<std::uint32_t>(kCGLRendererIDMatchingMask);
    if (masked == static_cast<std::uint32_t>(kCGLRendererGenericFloatID) || masked == static_cast<std::uint32_t>(kCGLRendererAppleSWID) ||
        masked == static_cast<std::uint32_t>(kCGLRendererGenericID))
    {
        return "Apple Software Renderer";
    }
    return conf::fmt::format("Apple OpenGL Renderer ({:#x})", rendererId);
}

template <CglRendererApi Api>
[[nodiscard]] auto describeProperty(Api const& api, RendererInfoHandle info, std::int32_t const index, CGLRendererProperty const prop) noexcept
    -> fn::optional<std::int32_t>
{
    std::int32_t value = 0;
    if (api.describeRenderer(info, index, static_cast<std::int32_t>(prop), &value) != kRendererErrorSuccess)
    {
        return std::nullopt;
    }
    return value;
}

template <CglRendererApi Api>
[[nodiscard]] auto enumerateAdapters(Api const& api, std::uint32_t const displayMask = kAllDisplaysMask) -> concurrency::Generator<Adapter>
{
    RendererInfoGuard const rendererInfo{displayMask, api};
    if (rendererInfo.empty())
    {
        co_return;
    }

    for (std::int32_t index = 0; index < rendererInfo.count(); ++index)
    {
        auto const rawRendererId = describeProperty(api, rendererInfo.handle(), index, kCGLRPRendererID);
        if (!rawRendererId)
        {
            continue;
        }

        Adapter::Description desc;
        desc.rendererId = static_cast<std::uint32_t>(*rawRendererId);
        desc.isAccelerated = describeProperty(api, rendererInfo.handle(), index, kCGLRPAccelerated).value_or(0) != 0;
        desc.isOnline = describeProperty(api, rendererInfo.handle(), index, kCGLRPOnline).value_or(0) != 0;
        desc.isRemovable = describeProperty(api, rendererInfo.handle(), index, kCGLRPRemovable).value_or(0) != 0;
        desc.displayMask = static_cast<std::uint32_t>(describeProperty(api, rendererInfo.handle(), index, kCGLRPDisplayMask).value_or(0));

        if (auto const majorVersion = describeProperty(api, rendererInfo.handle(), index, kCGLRPMajorGLVersion); majorVersion && *majorVersion > 0)
        {
            desc.majorGLVersion = static_cast<std::uint32_t>(*majorVersion);
        }

        if (auto const vramMB = describeProperty(api, rendererInfo.handle(), index, kCGLRPVideoMemoryMegabytes); vramMB && *vramMB > 0)
        {
            desc.memory = static_cast<std::uint64_t>(*vramMB) * kBytesPerMegabyte;
        }

        if (auto const texMB = describeProperty(api, rendererInfo.handle(), index, kCGLRPTextureMemoryMegabytes); texMB && *texMB > 0)
        {
            desc.textureMemory = static_cast<std::uint64_t>(*texMB) * kBytesPerMegabyte;
        }

        auto const regLow = describeProperty(api, rendererInfo.handle(), index, kCGLRPRegistryIDLow);
        auto const regHigh = describeProperty(api, rendererInfo.handle(), index, kCGLRPRegistryIDHigh);
        if (regLow && regHigh)
        {
            auto const low = static_cast<std::uint64_t>(static_cast<std::uint32_t>(*regLow));
            auto const high = static_cast<std::uint64_t>(static_cast<std::uint32_t>(*regHigh));
            desc.registryId = (high << 32u) | low;
        }

        if (auto strings = api.queryRendererStrings(desc.rendererId))
        {
            desc.vendorName = std::move(strings->vendor);
            desc.name = std::move(strings->renderer);
            desc.version = std::move(strings->version);
        }

        if (desc.name.empty())
        {
            desc.name = fallbackNameFromRendererId(desc.rendererId);
        }

        desc.vendor = vendorFromRendererInfo(desc.vendorName, desc.rendererId);

        co_yield Adapter{std::move(desc)};
    }
}

template <CglRendererApi Api>
auto enumerateAdapters(Api const&&, std::uint32_t = kAllDisplaysMask) -> concurrency::Generator<Adapter> = delete;

} // namespace morpheus::gfx::gl4::agl::detail
