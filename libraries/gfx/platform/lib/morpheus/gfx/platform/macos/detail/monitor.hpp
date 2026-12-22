#pragma once

#include <morpheus/core/concurrency/generator.hpp>
#include <morpheus/core/conformance/ranges.hpp>
#include <morpheus/gfx/platform/monitor.hpp>
#include <morpheus/gfx/platform/render_window.hpp>
#include <morpheus/gfx/platform/video_mode.hpp>

#include <boost/iterator/iterator_facade.hpp>
#include <fn/optional.hpp>

#include <algorithm>
#include <cmath>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace morpheus::gfx::macos::detail
{

using DisplayId = std::uint32_t;
using DisplayError = std::int32_t;
inline constexpr DisplayError kDisplayErrorSuccess = 0;

struct DisplayRect
{
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;

    [[nodiscard]] constexpr auto operator<=>(DisplayRect const& rhs) const noexcept = default;
};

using DisplayModeHandle = void const*;
using DisplayModeListHandle = void const*;

template <typename T>
concept CoreGraphicsDisplayApi = requires(T const& api,
                                          std::uint32_t maxDisplays,
                                          DisplayId* activeDisplays,
                                          std::uint32_t* displayCount,
                                          DisplayId displayId,
                                          DisplayModeListHandle modeList,
                                          std::size_t index,
                                          DisplayModeHandle mode) {
    { api.getActiveDisplayList(maxDisplays, activeDisplays, displayCount) } -> std::same_as<DisplayError>;
    { api.displayBounds(displayId) } -> std::same_as<DisplayRect>;
    { api.displayIsMain(displayId) } -> std::convertible_to<bool>;
    { api.copyAllDisplayModes(displayId) } -> std::same_as<DisplayModeListHandle>;
    { api.modeListCount(modeList) } -> std::convertible_to<std::size_t>;
    { api.modeListAt(modeList, index) } -> std::same_as<DisplayModeHandle>;
    { api.releaseModeList(modeList) } -> std::same_as<void>;
    { api.modeGetWidth(mode) } -> std::convertible_to<std::size_t>;
    { api.modeGetHeight(mode) } -> std::convertible_to<std::size_t>;
    { api.modeGetRefreshRate(mode) } -> std::convertible_to<double>;
    { api.displayRefreshRate(displayId) } -> std::convertible_to<double>;
};

struct SystemCoreGraphicsApi
{
    [[nodiscard]] static auto getActiveDisplayList(std::uint32_t maxDisplays, DisplayId* activeDisplays, std::uint32_t* displayCount) noexcept -> DisplayError;
    [[nodiscard]] static auto displayBounds(DisplayId displayId) noexcept -> DisplayRect;
    [[nodiscard]] static auto displayIsMain(DisplayId displayId) noexcept -> bool;
    [[nodiscard]] static auto copyAllDisplayModes(DisplayId displayId) noexcept -> DisplayModeListHandle;
    [[nodiscard]] static auto modeListCount(DisplayModeListHandle modeList) noexcept -> std::size_t;
    [[nodiscard]] static auto modeListAt(DisplayModeListHandle modeList, std::size_t index) noexcept -> DisplayModeHandle;
    static void releaseModeList(DisplayModeListHandle modeList) noexcept;
    [[nodiscard]] static auto modeGetWidth(DisplayModeHandle mode) noexcept -> std::size_t;
    [[nodiscard]] static auto modeGetHeight(DisplayModeHandle mode) noexcept -> std::size_t;
    [[nodiscard]] static auto modeGetRefreshRate(DisplayModeHandle mode) noexcept -> double;
    [[nodiscard]] static auto displayRefreshRate(DisplayId displayId) noexcept -> double;
};

static_assert(CoreGraphicsDisplayApi<SystemCoreGraphicsApi>);

class ActiveDisplayIterator : public boost::iterator_facade<ActiveDisplayIterator, DisplayId const, boost::random_access_traversal_tag>
{
public:
    constexpr ActiveDisplayIterator() noexcept = default;

    constexpr explicit ActiveDisplayIterator(DisplayId const* const current) noexcept
        : mCurrent(current)
    {}

    [[nodiscard]] constexpr auto operator[](std::ptrdiff_t const n) const noexcept -> DisplayId const& { return mCurrent[n]; }

private:
    friend class boost::iterator_core_access;

    [[nodiscard]] constexpr auto dereference() const noexcept -> DisplayId const& { return *mCurrent; }

    [[nodiscard]] constexpr auto equal(ActiveDisplayIterator const& other) const noexcept -> bool { return mCurrent == other.mCurrent; }

    constexpr void increment() noexcept { ++mCurrent; }

    constexpr void decrement() noexcept { --mCurrent; }

    constexpr void advance(std::ptrdiff_t const n) noexcept { mCurrent += n; }

    [[nodiscard]] constexpr auto distance_to(ActiveDisplayIterator const& other) const noexcept -> std::ptrdiff_t { return other.mCurrent - mCurrent; }

    DisplayId const* mCurrent = nullptr;
};

class ActiveDisplayList
{
public:
    using value_type = DisplayId;
    using const_iterator = ActiveDisplayIterator;
    using iterator = const_iterator;

    template <CoreGraphicsDisplayApi Api = SystemCoreGraphicsApi>
    explicit ActiveDisplayList(Api const& api = Api{})
        : mDisplays(fetchDisplays(api))
    {}

    [[nodiscard]] auto begin() const noexcept -> iterator { return iterator(mDisplays.data()); }

    [[nodiscard]] auto end() const noexcept -> iterator { return iterator(mDisplays.data() + mDisplays.size()); }

    [[nodiscard]] auto size() const noexcept -> std::size_t { return mDisplays.size(); }

    [[nodiscard]] auto empty() const noexcept -> bool { return mDisplays.empty(); }

private:
    template <CoreGraphicsDisplayApi Api>
    [[nodiscard]] static auto fetchDisplays(Api const& api) -> std::vector<DisplayId>
    {
        std::uint32_t displayCount = 0;
        if (api.getActiveDisplayList(0, nullptr, &displayCount) != kDisplayErrorSuccess || displayCount == 0)
        {
            return {};
        }

        std::vector<DisplayId> displays(displayCount);
        if (api.getActiveDisplayList(displayCount, displays.data(), &displayCount) != kDisplayErrorSuccess)
        {
            return {};
        }
        displays.resize(std::min<std::size_t>(displayCount, displays.size()));
        return displays;
    }

    std::vector<DisplayId> mDisplays;
};

static_assert(std::random_access_iterator<ActiveDisplayIterator>);
static_assert(conf::ranges::random_access_range<ActiveDisplayList>);

template <CoreGraphicsDisplayApi Api = SystemCoreGraphicsApi>
class DisplayModeIterator
    : public boost::iterator_facade<DisplayModeIterator<Api>, DisplayModeHandle const, boost::random_access_traversal_tag, DisplayModeHandle, std::ptrdiff_t>
{
public:
    using iterator_concept = std::random_access_iterator_tag;

    constexpr DisplayModeIterator() noexcept = default;

    constexpr DisplayModeIterator(Api const* const api, DisplayModeListHandle const modeList, std::ptrdiff_t const index) noexcept
        : mApi(api)
        , mModeList(modeList)
        , mIndex(index)
    {}

    [[nodiscard]] auto operator[](std::ptrdiff_t const n) const noexcept -> DisplayModeHandle
    {
        return mApi->modeListAt(mModeList, static_cast<std::size_t>(mIndex + n));
    }

private:
    friend class boost::iterator_core_access;

    [[nodiscard]] auto dereference() const noexcept -> DisplayModeHandle { return (*this)[0]; }

    [[nodiscard]] constexpr auto equal(DisplayModeIterator const& other) const noexcept -> bool
    {
        return mModeList == other.mModeList && mIndex == other.mIndex;
    }

    constexpr void increment() noexcept { ++mIndex; }

    constexpr void decrement() noexcept { --mIndex; }

    constexpr void advance(std::ptrdiff_t const n) noexcept { mIndex += n; }

    [[nodiscard]] constexpr auto distance_to(DisplayModeIterator const& other) const noexcept -> std::ptrdiff_t { return other.mIndex - mIndex; }

    Api const* mApi = nullptr;
    DisplayModeListHandle mModeList = nullptr;
    std::ptrdiff_t mIndex = 0;
};

template <CoreGraphicsDisplayApi Api = SystemCoreGraphicsApi>
class DisplayModeList
{
public:
    using value_type = DisplayModeHandle;
    using const_iterator = DisplayModeIterator<Api>;
    using iterator = const_iterator;

    explicit DisplayModeList(DisplayId const displayId)
    requires std::same_as<Api, SystemCoreGraphicsApi>
        : DisplayModeList(displayId, defaultSystemApi())
    {}

    explicit DisplayModeList(DisplayId const displayId, Api const& api)
        : mApi(&api)
        , mModeList(api.copyAllDisplayModes(displayId))
        , mCount(mModeList != nullptr ? api.modeListCount(mModeList) : 0u)
    {}

    DisplayModeList(DisplayId, Api const&&) = delete;

    DisplayModeList(DisplayModeList const&) = delete;
    auto operator=(DisplayModeList const&) -> DisplayModeList& = delete;

    DisplayModeList(DisplayModeList&& other) noexcept
        : mApi(other.mApi)
        , mModeList(std::exchange(other.mModeList, nullptr))
        , mCount(std::exchange(other.mCount, 0u))
    {}

    auto operator=(DisplayModeList&& other) noexcept -> DisplayModeList&
    {
        if (this != &other)
        {
            reset();
            mApi = other.mApi;
            mModeList = std::exchange(other.mModeList, nullptr);
            mCount = std::exchange(other.mCount, 0u);
        }
        return *this;
    }

    ~DisplayModeList() noexcept { reset(); }

    [[nodiscard]] auto begin() const noexcept -> iterator { return iterator(mApi, mModeList, 0); }

    [[nodiscard]] auto end() const noexcept -> iterator { return iterator(mApi, mModeList, static_cast<std::ptrdiff_t>(mCount)); }

    [[nodiscard]] auto size() const noexcept -> std::size_t { return mCount; }

    [[nodiscard]] auto empty() const noexcept -> bool { return mCount == 0u; }

private:
    static auto defaultSystemApi() noexcept -> SystemCoreGraphicsApi const&
    {
        static constexpr SystemCoreGraphicsApi api{};
        return api;
    }

    void reset() noexcept
    {
        if (mModeList != nullptr && mApi != nullptr)
        {
            mApi->releaseModeList(mModeList);
            mModeList = nullptr;
            mCount = 0u;
        }
    }

    Api const* mApi = nullptr;
    DisplayModeListHandle mModeList = nullptr;
    std::size_t mCount = 0u;
};

template <CoreGraphicsDisplayApi Api>
DisplayModeList(DisplayId, Api const&) -> DisplayModeList<Api>;

static_assert(std::random_access_iterator<DisplayModeIterator<>>);
static_assert(conf::ranges::random_access_range<DisplayModeList<>>);

[[nodiscard]] inline auto formatDisplayName(DisplayId const displayId) -> std::string
{
    return "Display " + std::to_string(displayId);
}

template <CoreGraphicsDisplayApi Api>
[[nodiscard]] auto findDisplayId(Monitor const& monitor, Api const& api) -> fn::optional<DisplayId>
{
    auto const activeDisplayList = ActiveDisplayList{api};
    auto const it = conf::ranges::find_if(activeDisplayList, [&monitor](auto const& displayId) { return formatDisplayName(displayId) == monitor.name(); });

    if (it != conf::ranges::end(activeDisplayList))
    {
        return *it;
    }

    return std::nullopt;
}

template <CoreGraphicsDisplayApi Api>
[[nodiscard]] auto enumerateMonitors(Api const& api) -> concurrency::Generator<Monitor>
{
    for (auto const displayId : ActiveDisplayList{api})
    {
        DisplayRect const bounds = api.displayBounds(displayId);
        bool const isPrimary = api.displayIsMain(displayId);

        co_yield Monitor{formatDisplayName(displayId),
                         static_cast<Monitor::PixelDiff>(bounds.x),
                         static_cast<Monitor::PixelDiff>(bounds.y),
                         static_cast<Monitor::Pixels>(bounds.width),
                         static_cast<Monitor::Pixels>(bounds.height),
                         isPrimary};
    }
}

template <CoreGraphicsDisplayApi Api>
auto enumerateMonitors(Api const&&) -> concurrency::Generator<Monitor> = delete;

template <CoreGraphicsDisplayApi Api>
[[nodiscard]] auto enumerateVideoModes(Monitor const& monitor, Api const& api) -> std::vector<VideoMode>
{
    std::vector<VideoMode> modes;

    auto const displayId = findDisplayId(monitor, api);
    if (!displayId)
    {
        return modes;
    }

    auto const toRoundedRefreshRate = [](double const rate) noexcept -> std::uint16_t
    {
        if (rate <= 0.0)
        {
            return 0u;
        }
        auto const maxVal = static_cast<double>(std::numeric_limits<std::uint16_t>::max());
        return static_cast<std::uint16_t>(std::min(std::round(rate), maxVal));
    };

    std::optional<std::uint16_t> fallbackRefreshRate;
    auto const getFallbackRefreshRate = [&]() -> std::uint16_t
    {
        if (!fallbackRefreshRate.has_value())
        {
            // CGDisplayModeGetRefreshRate returns 0 on some built-in/ProMotion displays (glfw#137);
            // fall back to the display's nominal refresh rate before defaulting to 60Hz.
            // Details here: https://github.com/glfw/glfw/issues/137
            auto const rate = toRoundedRefreshRate(api.displayRefreshRate(*displayId));
            fallbackRefreshRate = rate == 0u ? static_cast<std::uint16_t>(60u) : rate;
        }
        return *fallbackRefreshRate;
    };

    auto const getRefreshRate = [&](DisplayModeHandle const mode) -> std::uint16_t
    {
        auto const refreshRate = toRoundedRefreshRate(api.modeGetRefreshRate(mode));
        return refreshRate == 0u ? getFallbackRefreshRate() : refreshRate;
    };

    for (auto const mode : DisplayModeList{*displayId, api})
    {
        auto const width = static_cast<std::uint16_t>(api.modeGetWidth(mode));
        auto const height = static_cast<std::uint16_t>(api.modeGetHeight(mode));
        auto const refreshRate = getRefreshRate(mode);

        VideoMode const vm{width, height, 32, refreshRate};
        if (conf::ranges::find(modes, vm) == modes.end())
        {
            modes.push_back(vm);
        }
    }

    conf::ranges::sort(modes);
    return modes;
}

/// Calculate the Cocoa screen-relative content rectangle (bottom-left origin) for a window on a target screen.
/// The returned rect is suitable for `-[NSWindow initWithContentRect:styleMask:backing:defer:screen:]`.
[[nodiscard]] inline auto calculateCocoaContentRect(WindowConfig const& config, DisplayRect const screenFrame) noexcept -> DisplayRect
{
    if (screenFrame.width <= 0.0 || screenFrame.height <= 0.0)
    {
        auto const x = config.fullScreen ? 0.0 : static_cast<double>(config.startX);
        auto const y = config.fullScreen ? 0.0 : static_cast<double>(config.startY);
        return DisplayRect{x, y, static_cast<double>(config.width), static_cast<double>(config.height)};
    }

    Monitor const localMonitor{"", 0, 0, static_cast<Monitor::Pixels>(screenFrame.width), static_cast<Monitor::Pixels>(screenFrame.height), false};
    auto const rect = calculateWindowRect(config, localMonitor);
    auto const cocoaRelY = screenFrame.height - static_cast<double>(rect.y) - static_cast<double>(rect.height);
    return DisplayRect{static_cast<double>(rect.x), cocoaRelY, static_cast<double>(rect.width), static_cast<double>(rect.height)};
}

} // namespace morpheus::gfx::macos::detail
