#pragma once

#include <morpheus/core/concurrency/generator.hpp>
#include <morpheus/core/conformance/ranges.hpp>
#include <morpheus/gfx/platform/monitor.hpp>
#include <morpheus/gfx/platform/video_mode.hpp>

#include <boost/iterator/iterator_facade.hpp>

#include <CoreGraphics/CoreGraphics.h>

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace morpheus::gfx::macos::detail
{

template <typename T>
concept CoreGraphicsDisplayApi = requires(T const& api,
                                          std::uint32_t maxDisplays,
                                          CGDirectDisplayID* activeDisplays,
                                          std::uint32_t* displayCount,
                                          CGDirectDisplayID displayId,
                                          CFDictionaryRef options,
                                          CGDisplayModeRef mode) {
    { api.getActiveDisplayList(maxDisplays, activeDisplays, displayCount) } -> std::same_as<CGError>;
    { api.displayBounds(displayId) } -> std::same_as<CGRect>;
    { api.displayIsMain(displayId) } -> std::convertible_to<bool>;
    { api.copyAllDisplayModes(displayId, options) } -> std::same_as<CFArrayRef>;
    { api.modeGetWidth(mode) } -> std::convertible_to<std::size_t>;
    { api.modeGetHeight(mode) } -> std::convertible_to<std::size_t>;
    { api.modeGetRefreshRate(mode) } -> std::convertible_to<double>;
};

struct SystemCoreGraphicsApi
{
    [[nodiscard]] static auto getActiveDisplayList(std::uint32_t const maxDisplays,
                                                   CGDirectDisplayID* const activeDisplays,
                                                   std::uint32_t* const displayCount) noexcept -> CGError
    {
        // LCOV_EXCL_START
        return ::CGGetActiveDisplayList(maxDisplays, activeDisplays, displayCount);
        // LCOV_EXCL_STOP
    }

    [[nodiscard]] static auto displayBounds(CGDirectDisplayID const displayId) noexcept -> CGRect
    {
        // LCOV_EXCL_START
        return ::CGDisplayBounds(displayId);
        // LCOV_EXCL_STOP
    }

    [[nodiscard]] static auto displayIsMain(CGDirectDisplayID const displayId) noexcept -> bool
    {
        // LCOV_EXCL_START
        return ::CGDisplayIsMain(displayId) != 0;
        // LCOV_EXCL_STOP
    }

    [[nodiscard]] static auto copyAllDisplayModes(CGDirectDisplayID const displayId, CFDictionaryRef const options) noexcept -> CFArrayRef
    {
        // LCOV_EXCL_START
        return ::CGDisplayCopyAllDisplayModes(displayId, options);
        // LCOV_EXCL_STOP
    }

    [[nodiscard]] static auto modeGetWidth(CGDisplayModeRef const mode) noexcept -> std::size_t
    {
        // LCOV_EXCL_START
        return ::CGDisplayModeGetWidth(mode);
        // LCOV_EXCL_STOP
    }

    [[nodiscard]] static auto modeGetHeight(CGDisplayModeRef const mode) noexcept -> std::size_t
    {
        // LCOV_EXCL_START
        return ::CGDisplayModeGetHeight(mode);
        // LCOV_EXCL_STOP
    }

    [[nodiscard]] static auto modeGetRefreshRate(CGDisplayModeRef const mode) noexcept -> double
    {
        // LCOV_EXCL_START
        return ::CGDisplayModeGetRefreshRate(mode);
        // LCOV_EXCL_STOP
    }
};

static_assert(CoreGraphicsDisplayApi<SystemCoreGraphicsApi>);

class ActiveDisplayIterator : public boost::iterator_facade<ActiveDisplayIterator, CGDirectDisplayID const, boost::random_access_traversal_tag>
{
public:
    constexpr ActiveDisplayIterator() noexcept = default;

    constexpr explicit ActiveDisplayIterator(CGDirectDisplayID const* const current) noexcept
        : mCurrent(current)
    {}

    [[nodiscard]] constexpr auto operator[](std::ptrdiff_t const n) const noexcept -> CGDirectDisplayID const&
    {
        return mCurrent[n];
    }

private:
    friend class boost::iterator_core_access;

    [[nodiscard]] constexpr auto dereference() const noexcept -> CGDirectDisplayID const&
    {
        return *mCurrent;
    }

    [[nodiscard]] constexpr auto equal(ActiveDisplayIterator const& other) const noexcept -> bool
    {
        return mCurrent == other.mCurrent;
    }

    constexpr void increment() noexcept
    {
        ++mCurrent;
    }

    constexpr void decrement() noexcept
    {
        --mCurrent;
    }

    constexpr void advance(std::ptrdiff_t const n) noexcept
    {
        mCurrent += n;
    }

    [[nodiscard]] constexpr auto distance_to(ActiveDisplayIterator const& other) const noexcept -> std::ptrdiff_t
    {
        return other.mCurrent - mCurrent;
    }

    CGDirectDisplayID const* mCurrent = nullptr;
};

class ActiveDisplayList
{
public:
    using value_type = CGDirectDisplayID;
    using const_iterator = ActiveDisplayIterator;
    using iterator = const_iterator;

    template <CoreGraphicsDisplayApi Api = SystemCoreGraphicsApi>
    explicit ActiveDisplayList(Api const& api = Api{})
        : mDisplays(fetchDisplays(api))
    {}

    [[nodiscard]] auto begin() const noexcept -> iterator
    {
        return iterator(mDisplays.data());
    }

    [[nodiscard]] auto end() const noexcept -> iterator
    {
        return iterator(mDisplays.data() + mDisplays.size());
    }

    [[nodiscard]] auto size() const noexcept -> std::size_t
    {
        return mDisplays.size();
    }

    [[nodiscard]] auto empty() const noexcept -> bool
    {
        return mDisplays.empty();
    }

private:
    template <CoreGraphicsDisplayApi Api>
    [[nodiscard]] static auto fetchDisplays(Api const& api) -> std::vector<CGDirectDisplayID>
    {
        std::uint32_t displayCount = 0;
        if (api.getActiveDisplayList(0, nullptr, &displayCount) != kCGErrorSuccess || displayCount == 0)
        {
            return {};
        }

        std::vector<CGDirectDisplayID> displays(displayCount);
        if (api.getActiveDisplayList(displayCount, displays.data(), &displayCount) != kCGErrorSuccess)
        {
            return {};
        }
        displays.resize(std::min<std::size_t>(displayCount, displays.size()));
        return displays;
    }

    std::vector<CGDirectDisplayID> mDisplays;
};

static_assert(std::random_access_iterator<ActiveDisplayIterator>);
static_assert(conf::ranges::random_access_range<ActiveDisplayList>);

class DisplayModeIterator
    : public boost::iterator_facade<DisplayModeIterator, CGDisplayModeRef const, boost::random_access_traversal_tag, CGDisplayModeRef, std::ptrdiff_t>
{
public:
    using iterator_concept = std::random_access_iterator_tag;

    constexpr DisplayModeIterator() noexcept = default;

    constexpr DisplayModeIterator(CFArrayRef const modeList, CFIndex const index) noexcept
        : mModeList(modeList)
        , mIndex(index)
    {}

    [[nodiscard]] auto operator[](std::ptrdiff_t const n) const noexcept -> CGDisplayModeRef
    {
        return static_cast<CGDisplayModeRef>(const_cast<void*>(CFArrayGetValueAtIndex(mModeList, mIndex + static_cast<CFIndex>(n))));
    }

private:
    friend class boost::iterator_core_access;

    [[nodiscard]] auto dereference() const noexcept -> CGDisplayModeRef
    {
        return (*this)[0];
    }

    [[nodiscard]] constexpr auto equal(DisplayModeIterator const& other) const noexcept -> bool
    {
        return mModeList == other.mModeList && mIndex == other.mIndex;
    }

    constexpr void increment() noexcept
    {
        ++mIndex;
    }

    constexpr void decrement() noexcept
    {
        --mIndex;
    }

    constexpr void advance(std::ptrdiff_t const n) noexcept
    {
        mIndex += static_cast<CFIndex>(n);
    }

    [[nodiscard]] constexpr auto distance_to(DisplayModeIterator const& other) const noexcept -> std::ptrdiff_t
    {
        return static_cast<std::ptrdiff_t>(other.mIndex - mIndex);
    }

    CFArrayRef mModeList = nullptr;
    CFIndex mIndex = 0;
};

class DisplayModeList
{
public:
    using value_type = CGDisplayModeRef;
    using const_iterator = DisplayModeIterator;
    using iterator = const_iterator;

    template <CoreGraphicsDisplayApi Api = SystemCoreGraphicsApi>
    explicit DisplayModeList(CGDirectDisplayID const displayId, Api const& api = Api{}) noexcept(noexcept(api.copyAllDisplayModes(displayId, nullptr)))
        : mModeList(api.copyAllDisplayModes(displayId, nullptr))
        , mCount(mModeList ? CFArrayGetCount(mModeList.get()) : 0)
    {}

    [[nodiscard]] auto begin() const noexcept -> iterator
    {
        return iterator(mModeList.get(), 0);
    }

    [[nodiscard]] auto end() const noexcept -> iterator
    {
        return iterator(mModeList.get(), mCount);
    }

    [[nodiscard]] auto size() const noexcept -> std::size_t
    {
        return static_cast<std::size_t>(mCount);
    }

    [[nodiscard]] auto empty() const noexcept -> bool
    {
        return mCount == 0;
    }

private:
    struct CFReleaseDeleter
    {
        using pointer = CFArrayRef;

        void operator()(CFArrayRef const ref) const noexcept
        {
            if (ref != nullptr)
            {
                CFRelease(ref);
            }
        }
    };

    std::unique_ptr<CFArrayRef, CFReleaseDeleter> mModeList;
    CFIndex mCount = 0;
};

static_assert(std::random_access_iterator<DisplayModeIterator>);
static_assert(conf::ranges::random_access_range<DisplayModeList>);

template <CoreGraphicsDisplayApi Api>
[[nodiscard]] auto enumerateMonitors(Api const& api) -> concurrency::Generator<Monitor>
{
    for (auto const displayId : ActiveDisplayList{api})
    {
        CGRect const bounds = api.displayBounds(displayId);
        bool const isPrimary = api.displayIsMain(displayId);

        co_yield Monitor{"Display " + std::to_string(displayId),
                         static_cast<Monitor::PixelDiff>(bounds.origin.x),
                         static_cast<Monitor::PixelDiff>(bounds.origin.y),
                         static_cast<Monitor::Pixels>(bounds.size.width),
                         static_cast<Monitor::Pixels>(bounds.size.height),
                         isPrimary};
    }
}

template <CoreGraphicsDisplayApi Api>
auto enumerateMonitors(Api const&&) -> concurrency::Generator<Monitor> = delete;

template <CoreGraphicsDisplayApi Api>
[[nodiscard]] auto enumerateVideoModes(Api const& api) -> std::vector<VideoMode>
{
    std::vector<VideoMode> modes;

    auto const getRefreshRate = [&api](CGDisplayModeRef const mode)
    {
        auto const refreshRate = static_cast<std::uint16_t>(api.modeGetRefreshRate(mode));
        return refreshRate == 0 ? static_cast<std::uint16_t>(60u) : refreshRate;
    };

    for (auto const displayId : ActiveDisplayList{api})
    {
        for (auto const mode : DisplayModeList{displayId, api})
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
    }

    conf::ranges::sort(modes);
    return modes;
}

} // namespace morpheus::gfx::macos::detail
