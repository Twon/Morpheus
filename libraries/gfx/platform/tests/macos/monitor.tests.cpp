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

inline constexpr detail::DisplayError kDisplayErrorFailure = 1000;

class MockCoreGraphicsApi
{
public:
    MOCK_METHOD(detail::DisplayError, getActiveDisplayList, (std::uint32_t, detail::DisplayId*, std::uint32_t*), (const));
    MOCK_METHOD(detail::DisplayRect, displayBounds, (detail::DisplayId), (const));
    MOCK_METHOD(bool, displayIsMain, (detail::DisplayId), (const));
    MOCK_METHOD(detail::DisplayModeListHandle, copyAllDisplayModes, (detail::DisplayId), (const));
    MOCK_METHOD(std::size_t, modeListCount, (detail::DisplayModeListHandle), (const));
    MOCK_METHOD(detail::DisplayModeHandle, modeListAt, (detail::DisplayModeListHandle, std::size_t), (const));
    MOCK_METHOD(void, releaseModeList, (detail::DisplayModeListHandle), (const));
    MOCK_METHOD(std::size_t, modeGetWidth, (detail::DisplayModeHandle), (const));
    MOCK_METHOD(std::size_t, modeGetHeight, (detail::DisplayModeHandle), (const));
    MOCK_METHOD(double, modeGetRefreshRate, (detail::DisplayModeHandle), (const));
    MOCK_METHOD(double, displayRefreshRate, (detail::DisplayId), (const));
};

static_assert(detail::CoreGraphicsDisplayApi<MockCoreGraphicsApi>);

struct FakeDisplayMode
{
    std::size_t width = 0;
    std::size_t height = 0;
    double refreshRate = 0.0;
};

[[nodiscard]] auto toModeHandle(FakeDisplayMode const& mode) noexcept -> detail::DisplayModeHandle
{
    return &mode;
}

void expectActiveDisplays(StrictMock<MockCoreGraphicsApi>& api, std::vector<detail::DisplayId> const& displays)
{
    InSequence const seq;
    EXPECT_CALL(api, getActiveDisplayList(0u, IsNull(), NotNull()))
        .WillOnce(
            [count = static_cast<std::uint32_t>(displays.size())](std::uint32_t, detail::DisplayId*, std::uint32_t* const outCount)
            {
                *outCount = count;
                return detail::kDisplayErrorSuccess;
            });

    if (!displays.empty())
    {
        EXPECT_CALL(api, getActiveDisplayList(static_cast<std::uint32_t>(displays.size()), NotNull(), NotNull()))
            .WillOnce(
                [displays](std::uint32_t const maxDisplays, detail::DisplayId* const outDisplays, std::uint32_t* const outCount)
                {
                    auto const count = std::min<std::size_t>(maxDisplays, displays.size());
                    std::copy_n(displays.data(), count, outDisplays);
                    *outCount = static_cast<std::uint32_t>(count);
                    return detail::kDisplayErrorSuccess;
                });
    }
}

void expectModeList(StrictMock<MockCoreGraphicsApi>& api, detail::DisplayId const displayId, std::vector<detail::DisplayModeHandle> const& modes)
{
    detail::DisplayModeListHandle const handle = &modes;
    EXPECT_CALL(api, copyAllDisplayModes(displayId)).WillOnce(Return(handle));
    EXPECT_CALL(api, modeListCount(handle)).WillOnce(Return(modes.size()));
    if (!modes.empty())
    {
        EXPECT_CALL(api, modeListAt(handle, _)).WillRepeatedly([&modes](detail::DisplayModeListHandle, std::size_t const idx) { return modes[idx]; });
    }
    EXPECT_CALL(api, releaseModeList(handle)).Times(1);
}

void stubModeQueries(StrictMock<MockCoreGraphicsApi>& api, FakeDisplayMode const& mode)
{
    auto const handle = toModeHandle(mode);
    EXPECT_CALL(api, modeGetWidth(handle)).WillRepeatedly(Return(mode.width));
    EXPECT_CALL(api, modeGetHeight(handle)).WillRepeatedly(Return(mode.height));
    EXPECT_CALL(api, modeGetRefreshRate(handle)).WillRepeatedly(Return(mode.refreshRate));
}

} // namespace

TEST_CASE("ActiveDisplayList queries and iterates active displays", "[morpheus.gfx.macos.monitor]")
{
    StrictMock<MockCoreGraphicsApi> api;

    SECTION("Returns active displays and supports random-access iteration")
    {
        std::vector<detail::DisplayId> const expected{10u, 20u, 30u};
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

        std::vector<detail::DisplayId> collected(displays.begin(), displays.end());
        REQUIRE(collected == expected);
    }

    SECTION("Returns empty when first CGGetActiveDisplayList call fails")
    {
        EXPECT_CALL(api, getActiveDisplayList(0u, IsNull(), NotNull())).WillOnce(Return(kDisplayErrorFailure));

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
                [](std::uint32_t, detail::DisplayId*, std::uint32_t* const outCount)
                {
                    *outCount = 2u;
                    return detail::kDisplayErrorSuccess;
                });
        EXPECT_CALL(api, getActiveDisplayList(2u, NotNull(), NotNull())).WillOnce(Return(kDisplayErrorFailure));

        detail::ActiveDisplayList const displays{api};
        REQUIRE(displays.empty());
    }

    SECTION("Resizes when fewer displays are returned on the second call")
    {
        InSequence const seq;
        EXPECT_CALL(api, getActiveDisplayList(0u, IsNull(), NotNull()))
            .WillOnce(
                [](std::uint32_t, detail::DisplayId*, std::uint32_t* const outCount)
                {
                    *outCount = 3u;
                    return detail::kDisplayErrorSuccess;
                });
        EXPECT_CALL(api, getActiveDisplayList(3u, NotNull(), NotNull()))
            .WillOnce(
                [](std::uint32_t, detail::DisplayId* const outDisplays, std::uint32_t* const outCount)
                {
                    outDisplays[0] = 42u;
                    *outCount = 1u;
                    return detail::kDisplayErrorSuccess;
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
        EXPECT_CALL(api, copyAllDisplayModes(1u)).WillOnce(Return(nullptr));

        detail::DisplayModeList const modes{1u, api};
        REQUIRE(modes.empty());
        REQUIRE(modes.size() == 0u);
        REQUIRE(modes.begin() == modes.end());
    }

    SECTION("Returns empty for an empty mode list and releases handle")
    {
        std::vector<detail::DisplayModeHandle> const emptyModes{};
        expectModeList(api, 1u, emptyModes);

        detail::DisplayModeList const modes{1u, api};
        REQUIRE(modes.empty());
        REQUIRE(modes.size() == 0u);
    }

    SECTION("Iterates modes with random-access operations and supports move semantics")
    {
        FakeDisplayMode const modeA{1920, 1080, 60.0};
        FakeDisplayMode const modeB{2560, 1440, 120.0};
        FakeDisplayMode const modeC{3840, 2160, 60.0};
        std::vector<detail::DisplayModeHandle> const expected{toModeHandle(modeA), toModeHandle(modeB), toModeHandle(modeC)};

        expectModeList(api, 7u, expected);

        detail::DisplayModeList modes{7u, api};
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

        detail::DisplayModeList movedModes{std::move(modes)};
        REQUIRE(modes.empty());
        REQUIRE(movedModes.size() == 3u);

        std::vector<detail::DisplayModeHandle> collected(movedModes.begin(), movedModes.end());
        REQUIRE(collected == expected);
    }
}

TEST_CASE("enumerateMonitors yields monitors from mocked CoreGraphics API", "[morpheus.gfx.macos.monitor]")
{
    StrictMock<MockCoreGraphicsApi> api;

    SECTION("Yields primary and secondary monitors with bounds")
    {
        expectActiveDisplays(api, {1u, 2u});

        EXPECT_CALL(api, displayBounds(1u)).WillOnce(Return(detail::DisplayRect{0.0, 0.0, 2560.0, 1440.0}));
        EXPECT_CALL(api, displayIsMain(1u)).WillOnce(Return(true));

        EXPECT_CALL(api, displayBounds(2u)).WillOnce(Return(detail::DisplayRect{-1920.0, 100.0, 1920.0, 1080.0}));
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

TEST_CASE("enumerateVideoModes collects, deduplicates, and sorts modes for a specific monitor from mocked CoreGraphics API", "[morpheus.gfx.macos.monitor]")
{
    StrictMock<MockCoreGraphicsApi> api;

    Monitor const primaryMonitor{"Display 1", 0, 0, 3840, 2160, true};
    Monitor const secondaryMonitor{"Display 2", -1920, 100, 1920, 1080, false};

    SECTION("Returns only modes for the requested monitor, defaults 0Hz refresh rate to 60Hz, and sorts results")
    {
        FakeDisplayMode const mode4k60{3840, 2160, 60.0};
        FakeDisplayMode const mode1080ZeroHz{1920, 1080, 0.0};
        FakeDisplayMode const mode1080SixtyHz{1920, 1080, 60.0};
        FakeDisplayMode const mode720HighHz{1280, 720, 120.0};

        std::vector<detail::DisplayModeHandle> const primaryHandles{toModeHandle(mode4k60), toModeHandle(mode1080ZeroHz), toModeHandle(mode1080SixtyHz)};
        expectActiveDisplays(api, {1u, 2u});
        expectModeList(api, 1u, primaryHandles);
        stubModeQueries(api, mode4k60);
        stubModeQueries(api, mode1080ZeroHz);
        stubModeQueries(api, mode1080SixtyHz);
        EXPECT_CALL(api, displayRefreshRate(1u)).WillOnce(Return(0.0));

        auto const primaryModes = detail::enumerateVideoModes(primaryMonitor, api);
        std::vector<VideoMode> const expectedPrimary{
            VideoMode{1920, 1080, 32, 60},
            VideoMode{3840, 2160, 32, 60},
        };
        REQUIRE(primaryModes == expectedPrimary);

        // Querying secondary monitor must NOT include 4K mode from primary monitor.
        std::vector<detail::DisplayModeHandle> const secondaryHandles{toModeHandle(mode1080SixtyHz), toModeHandle(mode720HighHz)};
        expectActiveDisplays(api, {1u, 2u});
        expectModeList(api, 2u, secondaryHandles);
        stubModeQueries(api, mode720HighHz);

        auto const secondaryModes = detail::enumerateVideoModes(secondaryMonitor, api);
        std::vector<VideoMode> const expectedSecondary{
            VideoMode{1280,  720, 32, 120},
            VideoMode{1920, 1080, 32,  60},
        };
        REQUIRE(secondaryModes == expectedSecondary);
    }

    SECTION("Returns empty when the requested monitor is not among active displays")
    {
        expectActiveDisplays(api, {1u, 2u});

        Monitor const unknownMonitor{"Display 99", 0, 0, 1920, 1080, false};
        auto const modes = detail::enumerateVideoModes(unknownMonitor, api);
        REQUIRE(modes.empty());
    }

    SECTION("Returns empty when requested monitor mode list is nullptr")
    {
        expectActiveDisplays(api, {1u, 2u});
        EXPECT_CALL(api, copyAllDisplayModes(1u)).WillOnce(Return(nullptr));

        auto const modes = detail::enumerateVideoModes(primaryMonitor, api);
        REQUIRE(modes.empty());
    }

    SECTION("Returns empty when no active displays exist")
    {
        expectActiveDisplays(api, {});

        auto const modes = detail::enumerateVideoModes(primaryMonitor, api);
        REQUIRE(modes.empty());
    }

    SECTION("Falls back to displayRefreshRate once when mode refresh rates are 0Hz and rounds fractional rates")
    {
        FakeDisplayMode const mode4kZeroHz{3840, 2160, 0.0};
        FakeDisplayMode const mode1080ZeroHz{1920, 1080, 0.0};
        FakeDisplayMode const mode1080Explicit120Hz{1920, 1080, 120.0};

        std::vector<detail::DisplayModeHandle> const handles{toModeHandle(mode4kZeroHz), toModeHandle(mode1080ZeroHz), toModeHandle(mode1080Explicit120Hz)};
        expectActiveDisplays(api, {1u});
        expectModeList(api, 1u, handles);
        stubModeQueries(api, mode4kZeroHz);
        stubModeQueries(api, mode1080ZeroHz);
        stubModeQueries(api, mode1080Explicit120Hz);
        EXPECT_CALL(api, displayRefreshRate(1u)).WillOnce(Return(119.88));

        auto const modes = detail::enumerateVideoModes(primaryMonitor, api);
        std::vector<VideoMode> const expected{
            VideoMode{1920, 1080, 32, 120},
            VideoMode{3840, 2160, 32, 120},
        };
        REQUIRE(modes == expected);
    }
}

TEST_CASE("calculateCocoaContentRect converts WindowConfig to screen-relative Cocoa coordinates", "[morpheus.gfx.macos.monitor]")
{
    detail::DisplayRect const screenFrame{-1920.0, 0.0, 1920.0, 1080.0};

    SECTION("Positions windowed content relative to screen top-left converted to bottom-left origin")
    {
        WindowConfig config;
        config.width = 800;
        config.height = 600;
        config.startX = 100;
        config.startY = 200;
        config.fullScreen = false;

        detail::DisplayRect const rect = detail::calculateCocoaContentRect(config, screenFrame);
        REQUIRE(rect == detail::DisplayRect{100.0, 280.0, 800.0, 600.0}); // 1080 - 200 - 600
    }

    SECTION("Clamps oversized dimensions and out-of-bounds offset to target screen")
    {
        WindowConfig config;
        config.width = 3840;
        config.height = 2160;
        config.startX = 500;
        config.startY = 500;
        config.fullScreen = false;

        detail::DisplayRect const rect = detail::calculateCocoaContentRect(config, screenFrame);
        REQUIRE(rect == detail::DisplayRect{0.0, 0.0, 1920.0, 1080.0});
    }

    SECTION("Positions fullscreen window at screen origin")
    {
        WindowConfig config;
        config.width = 1920;
        config.height = 1080;
        config.startX = 150;
        config.startY = 250;
        config.fullScreen = true;

        detail::DisplayRect const rect = detail::calculateCocoaContentRect(config, screenFrame);
        REQUIRE(rect == detail::DisplayRect{0.0, 0.0, 1920.0, 1080.0});
    }

    SECTION("Falls back cleanly when screen frame has zero dimensions")
    {
        WindowConfig config;
        config.width = 800;
        config.height = 600;
        config.startX = 40;
        config.startY = 60;
        config.fullScreen = false;

        detail::DisplayRect const rect = detail::calculateCocoaContentRect(config, detail::DisplayRect{});
        REQUIRE(rect == detail::DisplayRect{40.0, 60.0, 800.0, 600.0});
    }
}

} // namespace morpheus::gfx::macos
