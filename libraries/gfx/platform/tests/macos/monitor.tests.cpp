#include <morpheus/gfx/platform/macos/detail/monitor.hpp>
#include <morpheus/gfx/platform/macos/monitor.hpp>

#include <catch2/catch_test_macros.hpp>
#include <gmock/gmock.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <vector>

namespace morpheus::gfx::macos
{

namespace
{

using namespace ::testing;

class MockCoreGraphicsApi
{
public:
    MOCK_METHOD(CGError, getActiveDisplayList, (std::uint32_t, CGDirectDisplayID*, std::uint32_t*), (const));
    MOCK_METHOD(CGRect, displayBounds, (CGDirectDisplayID), (const));
    MOCK_METHOD(bool, displayIsMain, (CGDirectDisplayID), (const));
    MOCK_METHOD(CFArrayRef, copyAllDisplayModes, (CGDirectDisplayID, CFDictionaryRef), (const));
    MOCK_METHOD(std::size_t, modeGetWidth, (CGDisplayModeRef), (const));
    MOCK_METHOD(std::size_t, modeGetHeight, (CGDisplayModeRef), (const));
    MOCK_METHOD(double, modeGetRefreshRate, (CGDisplayModeRef), (const));
};

static_assert(detail::CoreGraphicsDisplayApi<MockCoreGraphicsApi>);

struct FakeDisplayMode
{
    std::size_t width = 0;
    std::size_t height = 0;
    double refreshRate = 0.0;
};

[[nodiscard]] auto toModeRef(FakeDisplayMode const& mode) noexcept -> CGDisplayModeRef
{
    return reinterpret_cast<CGDisplayModeRef>(const_cast<FakeDisplayMode*>(&mode));
}

[[nodiscard]] auto makeModeArray(std::vector<CGDisplayModeRef> const& modes) -> CFArrayRef
{
    std::vector<void const*> rawPointers;
    rawPointers.reserve(modes.size());
    for (auto const mode : modes)
    {
        rawPointers.push_back(mode);
    }
    return CFArrayCreate(kCFAllocatorDefault, rawPointers.empty() ? nullptr : rawPointers.data(), static_cast<CFIndex>(rawPointers.size()), nullptr);
}

void expectActiveDisplays(StrictMock<MockCoreGraphicsApi>& api, std::vector<CGDirectDisplayID> const& displays)
{
    InSequence const seq;
    EXPECT_CALL(api, getActiveDisplayList(0u, IsNull(), NotNull()))
        .WillOnce(
            [count = static_cast<std::uint32_t>(displays.size())](std::uint32_t, CGDirectDisplayID*, std::uint32_t* const outCount)
            {
                *outCount = count;
                return kCGErrorSuccess;
            });

    if (!displays.empty())
    {
        EXPECT_CALL(api, getActiveDisplayList(static_cast<std::uint32_t>(displays.size()), NotNull(), NotNull()))
            .WillOnce(
                [displays](std::uint32_t const maxDisplays, CGDirectDisplayID* const outDisplays, std::uint32_t* const outCount)
                {
                    auto const count = std::min<std::size_t>(maxDisplays, displays.size());
                    std::copy_n(displays.data(), count, outDisplays);
                    *outCount = static_cast<std::uint32_t>(count);
                    return kCGErrorSuccess;
                });
    }
}

void stubModeQueries(StrictMock<MockCoreGraphicsApi>& api, FakeDisplayMode const& mode)
{
    auto const ref = toModeRef(mode);
    EXPECT_CALL(api, modeGetWidth(ref)).WillRepeatedly(Return(mode.width));
    EXPECT_CALL(api, modeGetHeight(ref)).WillRepeatedly(Return(mode.height));
    EXPECT_CALL(api, modeGetRefreshRate(ref)).WillRepeatedly(Return(mode.refreshRate));
}

} // namespace

TEST_CASE("ActiveDisplayList queries and iterates active displays", "[morpheus.gfx.macos.monitor]")
{
    StrictMock<MockCoreGraphicsApi> api;

    SECTION("Returns active displays and supports random-access iteration")
    {
        std::vector<CGDirectDisplayID> const expected{10u, 20u, 30u};
        expectActiveDisplays(api, expected);

        detail::ActiveDisplayList const displays{api};
        REQUIRE_FALSE(displays.empty());
        REQUIRE(displays.size() == 3u);

        auto it = displays.begin();
        REQUIRE(*it == 10u);
        REQUIRE(it[1] == 20u);
        REQUIRE(it[2] == 30u);
        REQUIRE(displays.end() - it == 3);

        it += 2;
        REQUIRE(*it == 30u);
        --it;
        REQUIRE(*it == 20u);

        std::vector<CGDirectDisplayID> collected(displays.begin(), displays.end());
        REQUIRE(collected == expected);
    }

    SECTION("Returns empty when first CGGetActiveDisplayList call fails")
    {
        EXPECT_CALL(api, getActiveDisplayList(0u, IsNull(), NotNull())).WillOnce(Return(kCGErrorFailure));

        detail::ActiveDisplayList const displays{api};
        REQUIRE(displays.empty());
        REQUIRE(displays.size() == 0u);
        REQUIRE(displays.begin() == displays.end());
    }

    SECTION("Returns empty when no displays are active")
    {
        expectActiveDisplays(api, {});

        detail::ActiveDisplayList const displays{api};
        REQUIRE(displays.empty());
        REQUIRE(displays.size() == 0u);
    }

    SECTION("Returns empty when second CGGetActiveDisplayList call fails")
    {
        InSequence const seq;
        EXPECT_CALL(api, getActiveDisplayList(0u, IsNull(), NotNull()))
            .WillOnce(
                [](std::uint32_t, CGDirectDisplayID*, std::uint32_t* const outCount)
                {
                    *outCount = 2u;
                    return kCGErrorSuccess;
                });
        EXPECT_CALL(api, getActiveDisplayList(2u, NotNull(), NotNull())).WillOnce(Return(kCGErrorFailure));

        detail::ActiveDisplayList const displays{api};
        REQUIRE(displays.empty());
    }

    SECTION("Resizes when fewer displays are returned on the second call")
    {
        InSequence const seq;
        EXPECT_CALL(api, getActiveDisplayList(0u, IsNull(), NotNull()))
            .WillOnce(
                [](std::uint32_t, CGDirectDisplayID*, std::uint32_t* const outCount)
                {
                    *outCount = 3u;
                    return kCGErrorSuccess;
                });
        EXPECT_CALL(api, getActiveDisplayList(3u, NotNull(), NotNull()))
            .WillOnce(
                [](std::uint32_t, CGDirectDisplayID* const outDisplays, std::uint32_t* const outCount)
                {
                    outDisplays[0] = 42u;
                    *outCount = 1u;
                    return kCGErrorSuccess;
                });

        detail::ActiveDisplayList const displays{api};
        REQUIRE(displays.size() == 1u);
        REQUIRE(*displays.begin() == 42u);
    }
}

TEST_CASE("DisplayModeList queries and iterates display modes", "[morpheus.gfx.macos.monitor]")
{
    StrictMock<MockCoreGraphicsApi> api;

    SECTION("Returns empty when copyAllDisplayModes returns nullptr")
    {
        EXPECT_CALL(api, copyAllDisplayModes(1u, IsNull())).WillOnce(Return(nullptr));

        detail::DisplayModeList const modes{1u, api};
        REQUIRE(modes.empty());
        REQUIRE(modes.size() == 0u);
        REQUIRE(modes.begin() == modes.end());
    }

    SECTION("Returns empty for an empty CFArray")
    {
        EXPECT_CALL(api, copyAllDisplayModes(1u, IsNull())).WillOnce(Return(makeModeArray({})));

        detail::DisplayModeList const modes{1u, api};
        REQUIRE(modes.empty());
        REQUIRE(modes.size() == 0u);
    }

    SECTION("Iterates modes with random-access operations")
    {
        FakeDisplayMode const modeA{1920, 1080, 60.0};
        FakeDisplayMode const modeB{2560, 1440, 120.0};
        FakeDisplayMode const modeC{3840, 2160, 60.0};
        std::vector<CGDisplayModeRef> const expected{toModeRef(modeA), toModeRef(modeB), toModeRef(modeC)};

        EXPECT_CALL(api, copyAllDisplayModes(7u, IsNull())).WillOnce(Return(makeModeArray(expected)));

        detail::DisplayModeList const modes{7u, api};
        REQUIRE_FALSE(modes.empty());
        REQUIRE(modes.size() == 3u);

        auto it = modes.begin();
        REQUIRE(*it == expected[0]);
        REQUIRE(it[1] == expected[1]);
        REQUIRE(it[2] == expected[2]);
        REQUIRE(modes.end() - it == 3);

        it += 2;
        REQUIRE(*it == expected[2]);
        --it;
        REQUIRE(*it == expected[1]);

        std::vector<CGDisplayModeRef> collected(modes.begin(), modes.end());
        REQUIRE(collected == expected);
    }
}

TEST_CASE("enumerateMonitors yields monitors from mocked CoreGraphics API", "[morpheus.gfx.macos.monitor]")
{
    StrictMock<MockCoreGraphicsApi> api;

    SECTION("Yields primary and secondary monitors with bounds")
    {
        expectActiveDisplays(api, {1u, 2u});

        EXPECT_CALL(api, displayBounds(1u)).WillOnce(Return(CGRectMake(0.0, 0.0, 2560.0, 1440.0)));
        EXPECT_CALL(api, displayIsMain(1u)).WillOnce(Return(true));

        EXPECT_CALL(api, displayBounds(2u)).WillOnce(Return(CGRectMake(-1920.0, 100.0, 1920.0, 1080.0)));
        EXPECT_CALL(api, displayIsMain(2u)).WillOnce(Return(false));

        std::vector<Monitor> monitors;
        for (auto const& monitor : detail::enumerateMonitors(api))
        {
            monitors.push_back(monitor);
        }

        REQUIRE(monitors.size() == 2u);
        REQUIRE(monitors[0] == Monitor{"Display 1", 0, 0, 2560, 1440, true});
        REQUIRE(monitors[1] == Monitor{"Display 2", -1920, 100, 1920, 1080, false});
    }

    SECTION("Yields nothing when no active displays exist")
    {
        expectActiveDisplays(api, {});

        std::vector<Monitor> monitors;
        for (auto const& monitor : detail::enumerateMonitors(api))
        {
            monitors.push_back(monitor);
        }

        REQUIRE(monitors.empty());
    }
}

TEST_CASE("enumerateVideoModes collects, deduplicates, and sorts modes from mocked CoreGraphics API", "[morpheus.gfx.macos.monitor]")
{
    StrictMock<MockCoreGraphicsApi> api;

    SECTION("Deduplicates across displays, defaults 0Hz refresh rate to 60Hz, and sorts results")
    {
        FakeDisplayMode const mode4k60{3840, 2160, 60.0};
        FakeDisplayMode const mode1080ZeroHz{1920, 1080, 0.0};
        FakeDisplayMode const mode1080SixtyHz{1920, 1080, 60.0};
        FakeDisplayMode const mode1440HighHz{2560, 1440, 120.0};

        expectActiveDisplays(api, {1u, 2u});
        EXPECT_CALL(api, copyAllDisplayModes(1u, IsNull())).WillOnce(Return(makeModeArray({toModeRef(mode4k60), toModeRef(mode1080ZeroHz)})));
        EXPECT_CALL(api, copyAllDisplayModes(2u, IsNull())).WillOnce(Return(makeModeArray({toModeRef(mode1080SixtyHz), toModeRef(mode1440HighHz)})));

        stubModeQueries(api, mode4k60);
        stubModeQueries(api, mode1080ZeroHz);
        stubModeQueries(api, mode1080SixtyHz);
        stubModeQueries(api, mode1440HighHz);

        auto const modes = detail::enumerateVideoModes(api);

        std::vector<VideoMode> const expected{
            VideoMode{1920, 1080, 32,  60},
            VideoMode{2560, 1440, 32, 120},
            VideoMode{3840, 2160, 32,  60},
        };
        REQUIRE(modes == expected);
    }

    SECTION("Skips displays whose mode list is nullptr")
    {
        FakeDisplayMode const mode1080{1920, 1080, 60.0};

        expectActiveDisplays(api, {1u, 2u});
        EXPECT_CALL(api, copyAllDisplayModes(1u, IsNull())).WillOnce(Return(nullptr));
        EXPECT_CALL(api, copyAllDisplayModes(2u, IsNull())).WillOnce(Return(makeModeArray({toModeRef(mode1080)})));
        stubModeQueries(api, mode1080);

        auto const modes = detail::enumerateVideoModes(api);
        REQUIRE(modes == std::vector<VideoMode>{
                             VideoMode{1920, 1080, 32, 60}
        });
    }

    SECTION("Returns empty when no active displays exist")
    {
        expectActiveDisplays(api, {});

        auto const modes = detail::enumerateVideoModes(api);
        REQUIRE(modes.empty());
    }
}

} // namespace morpheus::gfx::macos
