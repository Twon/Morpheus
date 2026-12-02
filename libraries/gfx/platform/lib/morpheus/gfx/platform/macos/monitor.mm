#include <morpheus/core/conformance/ranges.hpp>
#include <morpheus/gfx/platform/macos/monitor.hpp>

#include <boost/iterator/iterator_facade.hpp>

#include <CoreGraphics/CoreGraphics.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace morpheus::gfx::macos {

namespace {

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

    ActiveDisplayList()
        : mDisplays([]() -> std::vector<CGDirectDisplayID> {
            // LCOV_EXCL_START
            std::uint32_t displayCount = 0;
            if (CGGetActiveDisplayList(0, nullptr, &displayCount) != kCGErrorSuccess || displayCount == 0) {
                return {};
            }

            std::vector<CGDirectDisplayID> displays(displayCount);
            if (CGGetActiveDisplayList(displayCount, displays.data(), &displayCount) != kCGErrorSuccess) {
                return {};
            }
            displays.resize(displayCount);
            return displays;
            // LCOV_EXCL_STOP
        }())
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

    explicit DisplayModeList(CGDirectDisplayID const displayId) noexcept
        : mModeList(CGDisplayCopyAllDisplayModes(displayId, nullptr))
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
    struct CFReleaseDeleter {
        using pointer = CFArrayRef;

        void operator()(CFArrayRef const ref) const noexcept
        {
            if (ref != nullptr) {
                CFRelease(ref);
            }
        }
    };

    std::unique_ptr<CFArrayRef, CFReleaseDeleter> mModeList;
    CFIndex mCount = 0;
};

static_assert(std::random_access_iterator<DisplayModeIterator>);
static_assert(conf::ranges::random_access_range<DisplayModeList>);

} // namespace

auto enumerateMonitors() -> concurrency::Generator<Monitor>
{
    // LCOV_EXCL_START
    for (auto const displayId : ActiveDisplayList{}) {
        CGRect bounds = CGDisplayBounds(displayId);
        bool const isPrimary = CGDisplayIsMain(displayId);

        co_yield Monitor{"Display " + std::to_string(displayId),           static_cast<Monitor::PixelDiff>(bounds.origin.x),
                         static_cast<Monitor::PixelDiff>(bounds.origin.y), static_cast<Monitor::Pixels>(bounds.size.width),
                         static_cast<Monitor::Pixels>(bounds.size.height), isPrimary};
    }
    // LCOV_EXCL_STOP
}

auto enumerateVideoModes() -> std::vector<VideoMode>
{
    std::vector<VideoMode> modes;
    // LCOV_EXCL_START
    @autoreleasepool {
        auto const getRefreshRate = [](CGDisplayModeRef const mode) {
            auto const refreshRate = static_cast<std::uint16_t>(CGDisplayModeGetRefreshRate(mode));
            return refreshRate == 0 ? static_cast<std::uint16_t>(60u) : refreshRate;
        };

        for (auto const displayId : ActiveDisplayList{}) {
            for (auto const mode : DisplayModeList{displayId}) {
                auto const width = static_cast<std::uint16_t>(CGDisplayModeGetWidth(mode));
                auto const height = static_cast<std::uint16_t>(CGDisplayModeGetHeight(mode));
                auto const refreshRate = getRefreshRate(mode);

                VideoMode const vm{width, height, 32, refreshRate};
                if (conf::ranges::find(modes, vm) == modes.end()) {
                    modes.push_back(vm);
                }
            }
        }
    }
    // LCOV_EXCL_STOP

    conf::ranges::sort(modes);
    return modes;
}

} // namespace morpheus::gfx::macos
