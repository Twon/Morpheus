#include <morpheus/gfx/gl4/agl/adapter.hpp>
#include <morpheus/gfx/gl4/agl/context.hpp>
#include <morpheus/gfx/gl4/agl/detail/adapter.hpp>
#include <morpheus/gfx/gl4/render_system.hpp>
#include <morpheus/gfx/gl4/traits.hpp>
#include <morpheus/gfx/platform/concepts/adapter.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/gfx/platform/monitor.hpp>

#include <catch2/catch_test_macros.hpp>
#include <fn/optional.hpp>
#include <gmock/gmock.h>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace morpheus::gfx::gl4::agl
{

namespace
{

using namespace ::testing;

inline constexpr detail::RendererError kRendererErrorFailure = static_cast<detail::RendererError>(kCGLBadRendererInfo);

class MockCglRendererApi
{
public:
    MOCK_METHOD(detail::RendererError, queryRendererInfo, (std::uint32_t, detail::RendererInfoHandle*, std::int32_t*), (const));
    MOCK_METHOD(detail::RendererError, destroyRendererInfo, (detail::RendererInfoHandle), (const));
    MOCK_METHOD(detail::RendererError, describeRenderer, (detail::RendererInfoHandle, std::int32_t, std::int32_t, std::int32_t*), (const));
    MOCK_METHOD(fn::optional<detail::RendererStrings>, queryRendererStrings, (std::uint32_t), (const));
};

static_assert(detail::CglRendererApi<MockCglRendererApi>);

struct FakeRenderer
{
    std::unordered_map<std::int32_t, std::int32_t> properties;
    fn::optional<detail::RendererStrings> strings;
};

void
expectRenderers(StrictMock<MockCglRendererApi>& api, std::vector<FakeRenderer> const& renderers, std::uint32_t const displayMask = detail::kAllDisplaysMask)
{
    auto* const handle = const_cast<void*>(static_cast<void const*>(&renderers));
    EXPECT_CALL(api, queryRendererInfo(displayMask, NotNull(), NotNull()))
        .WillOnce(
            [handle,
             count = static_cast<std::int32_t>(renderers.size())](std::uint32_t, detail::RendererInfoHandle* const outInfo, std::int32_t* const outCount)
            {
                *outInfo = handle;
                *outCount = count;
                return detail::kRendererErrorSuccess;
            });

    EXPECT_CALL(api, describeRenderer(handle, _, _, NotNull()))
        .WillRepeatedly(
            [&renderers](detail::RendererInfoHandle, std::int32_t const index, std::int32_t const prop, std::int32_t* const outValue)
            {
                if (index < 0 || static_cast<std::size_t>(index) >= renderers.size())
                {
                    return kRendererErrorFailure;
                }
                auto const& props = renderers[static_cast<std::size_t>(index)].properties;
                auto const it = props.find(prop);
                if (it == props.end())
                {
                    return static_cast<detail::RendererError>(kCGLBadProperty);
                }
                *outValue = it->second;
                return detail::kRendererErrorSuccess;
            });

    for (auto const& renderer : renderers)
    {
        if (auto const idIt = renderer.properties.find(static_cast<std::int32_t>(kCGLRPRendererID)); idIt != renderer.properties.end())
        {
            auto const rendererId = static_cast<std::uint32_t>(idIt->second);
            EXPECT_CALL(api, queryRendererStrings(rendererId)).WillOnce(Return(renderer.strings));
        }
    }

    EXPECT_CALL(api, destroyRendererInfo(handle)).WillOnce(Return(detail::kRendererErrorSuccess));
}

} // namespace

TEST_CASE("Concept checks and metadata for AGL adapters", "[morpheus.gfx.gl4.agl.adapter]")
{
    STATIC_REQUIRE(gfx::concepts::Adapter<Adapter>);
    STATIC_REQUIRE(gfx::concepts::AdapterRange<AdapterList>);
    STATIC_REQUIRE(gfx::concepts::AdapterRange<concurrency::Generator<Adapter>>);
    STATIC_REQUIRE(gfx::concepts::RenderSystem<gl4::RenderSystem<gl4::GL4Traits>>);
    STATIC_REQUIRE(std::same_as<gl4::RenderSystem<gl4::GL4Traits>::Adapter, Adapter>);

    SECTION("Default constructor yields empty adapter")
    {
        Adapter const adapter;
        REQUIRE(adapter.id() == 0u);
        REQUIRE(adapter.name().empty());
        REQUIRE(adapter.vendor() == Vendor::Unknown);
        REQUIRE(adapter.vendorName().empty());
        REQUIRE(adapter.version().empty());
        REQUIRE(adapter.registryId() == 0u);
        REQUIRE(adapter.memory() == 0u);
        REQUIRE(adapter.textureMemory() == 0u);
        REQUIRE(adapter.displayMask() == 0u);
        REQUIRE(adapter.majorGLVersion() == 0u);
        REQUIRE_FALSE(adapter.isAccelerated());
        REQUIRE_FALSE(adapter.isOnline());
        REQUIRE_FALSE(adapter.isRemovable());
    }

    SECTION("Description constructor populates metadata, supports comparison and video mode queries")
    {
        Adapter const primary{
            Adapter::Description{
                                 .rendererId = 0x01027F00u,
                                 .name = "Apple M4 Max",
                                 .vendor = Vendor::Apple,
                                 .vendorName = "Apple",
                                 .version = "4.1 Metal - 89.3",
                                 .registryId = 0x000000010000042Au,
                                 .memory = 16ULL * 1024 * 1024 * 1024,
                                 .textureMemory = 12ULL * 1024 * 1024 * 1024,
                                 .displayMask = 0x00000003u,
                                 .majorGLVersion = 4u,
                                 .isAccelerated = true,
                                 .isOnline = true,
                                 .isRemovable = false,
                                 }
        };

        Adapter const external{
            Adapter::Description{
                                 .rendererId = 0x01021C00u,
                                 .name = "AMD Radeon RX 6800 XT",
                                 .vendor = Vendor::AmdAti,
                                 .vendorName = "ATI Technologies Inc.",
                                 .version = "4.1 ATI-4.8.15",
                                 .registryId = 0x0000000200000999u,
                                 .memory = 16ULL * 1024 * 1024 * 1024,
                                 .textureMemory = 16ULL * 1024 * 1024 * 1024,
                                 .displayMask = 0x00000004u,
                                 .majorGLVersion = 4u,
                                 .isAccelerated = true,
                                 .isOnline = false,
                                 .isRemovable = true,
                                 }
        };

        REQUIRE(primary.id() == 0x01027F00u);
        REQUIRE(primary.name() == "Apple M4 Max");
        REQUIRE(primary.vendor() == Vendor::Apple);
        REQUIRE(primary.vendorName() == "Apple");
        REQUIRE(primary.version() == "4.1 Metal - 89.3");
        REQUIRE(primary.registryId() == 0x000000010000042Au);
        REQUIRE(primary.memory() == 16ULL * 1024 * 1024 * 1024);
        REQUIRE(primary.textureMemory() == 12ULL * 1024 * 1024 * 1024);
        REQUIRE(primary.displayMask() == 0x00000003u);
        REQUIRE(primary.majorGLVersion() == 4u);
        REQUIRE(primary.isAccelerated());
        REQUIRE(primary.isOnline());
        REQUIRE_FALSE(primary.isRemovable());

        REQUIRE(primary == primary);
        REQUIRE(primary != external);
        REQUIRE(external.isRemovable());

        Monitor const monitor{"Mock Display", 0, 0, 1920, 1080, true};
        [[maybe_unused]] auto const modes = primary.getVideoModes(monitor);
    }
}

TEST_CASE("AGL detail helpers classify vendors and fallback names", "[morpheus.gfx.gl4.agl.adapter]")
{
    SECTION("containsWordCaseInsensitive handles edge cases and word boundaries")
    {
        REQUIRE_FALSE(detail::containsWordCaseInsensitive("Apple", ""));
        REQUIRE_FALSE(detail::containsWordCaseInsensitive("ATI", "ATI Technologies"));
        REQUIRE(detail::containsWordCaseInsensitive("Apple Inc.", "aPpLe"));
        REQUIRE_FALSE(detail::containsWordCaseInsensitive("Apple Inc.", "NVIDIA"));
        REQUIRE_FALSE(detail::containsWordCaseInsensitive("NVIDIA Corporation", "ati"));
        REQUIRE(detail::containsWordCaseInsensitive("Corporation ATI", "ati"));
    }

    SECTION("vendorFromRendererInfo resolves GL_VENDOR strings and renderer IDs")
    {
        REQUIRE(detail::vendorFromRendererInfo("Apple Inc.", 0u) == Vendor::Apple);
        REQUIRE(detail::vendorFromRendererInfo("ATI Technologies Inc.", 0u) == Vendor::AmdAti);
        REQUIRE(detail::vendorFromRendererInfo("AMD", 0u) == Vendor::AmdAti);
        REQUIRE(detail::vendorFromRendererInfo("Advanced Micro Devices, Inc.", 0u) == Vendor::AmdAti);
        REQUIRE(detail::vendorFromRendererInfo("NVIDIA Corporation", 0u) == Vendor::NVidia);
        REQUIRE(detail::vendorFromRendererInfo("Intel Inc.", 0u) == Vendor::Intel);
        REQUIRE(detail::vendorFromRendererInfo("Unknown Corporation", 0u) == Vendor::Unknown);

        REQUIRE(detail::vendorFromRendererInfo("", static_cast<std::uint32_t>(kCGLRendererGenericFloatID)) == Vendor::Apple);
        REQUIRE(detail::vendorFromRendererInfo("", 0x01027F00u) == Vendor::Apple);
        REQUIRE(detail::vendorFromRendererInfo("Unknown Vendor", static_cast<std::uint32_t>(kCGLRendererATIRadeonX4000ID)) == Vendor::AmdAti);
        REQUIRE(detail::vendorFromRendererInfo("", static_cast<std::uint32_t>(kCGLRendererGeForceID)) == Vendor::NVidia);
        REQUIRE(detail::vendorFromRendererInfo("", static_cast<std::uint32_t>(kCGLRendererIntelHD5000ID)) == Vendor::Intel);
        REQUIRE(detail::vendorFromRendererInfo("", 0x00040000u) == Vendor::Unknown);
    }

    SECTION("fallbackNameFromRendererId returns descriptive names")
    {
        REQUIRE(detail::fallbackNameFromRendererId(static_cast<std::uint32_t>(kCGLRendererGenericFloatID)) == "Apple Software Renderer");
        REQUIRE(detail::fallbackNameFromRendererId(static_cast<std::uint32_t>(kCGLRendererAppleSWID)) == "Apple Software Renderer");
        REQUIRE(detail::fallbackNameFromRendererId(0x01020400u) == "Apple Software Renderer");
        REQUIRE(detail::fallbackNameFromRendererId(0x01021C00u) == "Apple OpenGL Renderer (0x1021c00)");
    }
}

TEST_CASE("RendererInfoGuard manages CGL renderer info lifecycle", "[morpheus.gfx.gl4.agl.adapter]")
{
    StrictMock<MockCglRendererApi> api;

    SECTION("Destroys handle on scope exit and supports move semantics")
    {
        int dummyA = 1;
        int dummyB = 2;
        detail::RendererInfoHandle const handleA = &dummyA;
        detail::RendererInfoHandle const handleB = &dummyB;

        EXPECT_CALL(api, queryRendererInfo(0x1u, NotNull(), NotNull()))
            .WillOnce(
                [handleA](std::uint32_t, detail::RendererInfoHandle* const outInfo, std::int32_t* const outCount)
                {
                    *outInfo = handleA;
                    *outCount = 2;
                    return detail::kRendererErrorSuccess;
                });
        EXPECT_CALL(api, queryRendererInfo(0x2u, NotNull(), NotNull()))
            .WillOnce(
                [handleB](std::uint32_t, detail::RendererInfoHandle* const outInfo, std::int32_t* const outCount)
                {
                    *outInfo = handleB;
                    *outCount = 1;
                    return detail::kRendererErrorSuccess;
                });
        EXPECT_CALL(api, destroyRendererInfo(handleA)).WillOnce(Return(detail::kRendererErrorSuccess));
        EXPECT_CALL(api, destroyRendererInfo(handleB)).WillOnce(Return(detail::kRendererErrorSuccess));

        detail::RendererInfoGuard guardA{0x1u, api};
        REQUIRE_FALSE(guardA.empty());
        REQUIRE(guardA.handle() == handleA);
        REQUIRE(guardA.count() == 2);

        detail::RendererInfoGuard moved{std::move(guardA)};
        REQUIRE(guardA.empty());
        REQUIRE(moved.handle() == handleA);
        REQUIRE(moved.count() == 2);

        detail::RendererInfoGuard guardB{0x2u, api};
        moved = std::move(guardB);
        REQUIRE(guardB.empty());
        REQUIRE(moved.handle() == handleB);
        REQUIRE(moved.count() == 1);
    }

    SECTION("Handles query failure and negative counts cleanly")
    {
        EXPECT_CALL(api, queryRendererInfo(detail::kAllDisplaysMask, NotNull(), NotNull())).WillOnce(Return(kRendererErrorFailure));
        detail::RendererInfoGuard const failed{detail::kAllDisplaysMask, api};
        REQUIRE(failed.empty());
        REQUIRE(failed.handle() == nullptr);
        REQUIRE(failed.count() == 0);

        int dummy = 0;
        EXPECT_CALL(api, queryRendererInfo(0x3u, NotNull(), NotNull()))
            .WillOnce(
                [&dummy](std::uint32_t, detail::RendererInfoHandle* const outInfo, std::int32_t* const outCount)
                {
                    *outInfo = &dummy;
                    *outCount = -1;
                    return detail::kRendererErrorSuccess;
                });
        EXPECT_CALL(api, destroyRendererInfo(&dummy)).WillOnce(Return(detail::kRendererErrorSuccess));

        detail::RendererInfoGuard const negativeCount{0x3u, api};
        REQUIRE(negativeCount.empty());
        REQUIRE(negativeCount.count() == 0);
    }
}

TEST_CASE("detail::enumerateAdapters maps mocked CGL renderer properties", "[morpheus.gfx.gl4.agl.adapter]")
{
    StrictMock<MockCglRendererApi> api;

    SECTION("Enumerates multiple hardware and software renderers with full metadata")
    {
        std::vector<FakeRenderer> const renderers{
            FakeRenderer{
                         .properties =
                         {
                         {static_cast<std::int32_t>(kCGLRPRendererID), static_cast<std::int32_t>(0x01027F00u)},
                         {static_cast<std::int32_t>(kCGLRPAccelerated), 1},
                         {static_cast<std::int32_t>(kCGLRPOnline), 1},
                         {static_cast<std::int32_t>(kCGLRPRemovable), 0},
                         {static_cast<std::int32_t>(kCGLRPDisplayMask), 0x00000001},
                         {static_cast<std::int32_t>(kCGLRPMajorGLVersion), 4},
                         {static_cast<std::int32_t>(kCGLRPVideoMemoryMegabytes), 16384},
                         {static_cast<std::int32_t>(kCGLRPTextureMemoryMegabytes), 8192},
                         {static_cast<std::int32_t>(kCGLRPRegistryIDLow), static_cast<std::int32_t>(0x80001234u)},
                         {static_cast<std::int32_t>(kCGLRPRegistryIDHigh), 0x00000001},
                         },    .strings =
    detail::RendererStrings{
    .vendor = "Apple",
    .renderer = "Apple M4 Pro",
    .version = "4.1 Metal - 89.3",
    }, },
            FakeRenderer{
                         .properties =
                         {
                         {static_cast<std::int32_t>(kCGLRPRendererID), static_cast<std::int32_t>(0x01021C00u)},
                         {static_cast<std::int32_t>(kCGLRPAccelerated), 1},
                         {static_cast<std::int32_t>(kCGLRPOnline), 0},
                         {static_cast<std::int32_t>(kCGLRPRemovable), 1},
                         {static_cast<std::int32_t>(kCGLRPDisplayMask), 0x00000002},
                         {static_cast<std::int32_t>(kCGLRPMajorGLVersion), 4},
                         {static_cast<std::int32_t>(kCGLRPVideoMemoryMegabytes), 8192},
                         {static_cast<std::int32_t>(kCGLRPTextureMemoryMegabytes), -1},
                         {static_cast<std::int32_t>(kCGLRPRegistryIDLow), 0x0000ABCD},
                         }, .strings = std::nullopt,
                         },
            FakeRenderer{
                         .properties =
                         {
                         {static_cast<std::int32_t>(kCGLRPRendererID), static_cast<std::int32_t>(0x01020400u)},
                         {static_cast<std::int32_t>(kCGLRPAccelerated), 0},
                         {static_cast<std::int32_t>(kCGLRPOnline), 1},
                         {static_cast<std::int32_t>(kCGLRPRemovable), 0},
                         {static_cast<std::int32_t>(kCGLRPDisplayMask), static_cast<std::int32_t>(0xFFFFFFFFu)},
                         {static_cast<std::int32_t>(kCGLRPMajorGLVersion), 4},
                         {static_cast<std::int32_t>(kCGLRPVideoMemoryMegabytes), 0},
                         {static_cast<std::int32_t>(kCGLRPTextureMemoryMegabytes), 0},
                         {static_cast<std::int32_t>(kCGLRPRegistryIDLow), 0},
                         {static_cast<std::int32_t>(kCGLRPRegistryIDHigh), 0},
                         },    .strings =
    detail::RendererStrings{
    .vendor = "Apple Inc.",
    .renderer = "Apple Software Renderer",
    .version = "4.1 APPLE-24.0.2",
    }, },
        };

        expectRenderers(api, renderers);

        AdapterList collected;
        for (auto const& adapter : detail::enumerateAdapters(api))
        {
            collected.push_back(adapter);
        }

        REQUIRE(collected.size() == 3u);

        REQUIRE(collected[0].id() == 0x01027F00u);
        REQUIRE(collected[0].name() == "Apple M4 Pro");
        REQUIRE(collected[0].vendor() == Vendor::Apple);
        REQUIRE(collected[0].vendorName() == "Apple");
        REQUIRE(collected[0].version() == "4.1 Metal - 89.3");
        REQUIRE(collected[0].registryId() == 0x0000000180001234ULL);
        REQUIRE(collected[0].memory() == 16384ULL * detail::kBytesPerMegabyte);
        REQUIRE(collected[0].textureMemory() == 8192ULL * detail::kBytesPerMegabyte);
        REQUIRE(collected[0].displayMask() == 0x00000001u);
        REQUIRE(collected[0].majorGLVersion() == 4u);
        REQUIRE(collected[0].isAccelerated());
        REQUIRE(collected[0].isOnline());
        REQUIRE_FALSE(collected[0].isRemovable());

        REQUIRE(collected[1].id() == 0x01021C00u);
        REQUIRE(collected[1].name() == "Apple OpenGL Renderer (0x1021c00)");
        REQUIRE(collected[1].vendor() == Vendor::AmdAti);
        REQUIRE(collected[1].vendorName().empty());
        REQUIRE(collected[1].version().empty());
        REQUIRE(collected[1].registryId() == 0u);
        REQUIRE(collected[1].memory() == 8192ULL * detail::kBytesPerMegabyte);
        REQUIRE(collected[1].textureMemory() == 0u);
        REQUIRE(collected[1].isAccelerated());
        REQUIRE_FALSE(collected[1].isOnline());
        REQUIRE(collected[1].isRemovable());

        REQUIRE(collected[2].id() == 0x01020400u);
        REQUIRE(collected[2].name() == "Apple Software Renderer");
        REQUIRE(collected[2].vendor() == Vendor::Apple);
        REQUIRE(collected[2].vendorName() == "Apple Inc.");
        REQUIRE(collected[2].version() == "4.1 APPLE-24.0.2");
        REQUIRE(collected[2].registryId() == 0u);
        REQUIRE(collected[2].memory() == 0u);
        REQUIRE_FALSE(collected[2].isAccelerated());
        REQUIRE(collected[2].isOnline());
        REQUIRE_FALSE(collected[2].isRemovable());
    }

    SECTION("Skips renderer entries missing kCGLRPRendererID")
    {
        std::vector<FakeRenderer> const renderers{
            FakeRenderer{.properties = {}, .strings = std::nullopt},
            FakeRenderer{
                         .properties =
                    {
                        {static_cast<std::int32_t>(kCGLRPRendererID), static_cast<std::int32_t>(kCGLRendererIntelHD5000ID)},
                        {static_cast<std::int32_t>(kCGLRPAccelerated), 1},
                    }, .strings =
                    detail::RendererStrings{
                        .vendor = "Intel Inc.",
                        .renderer = "",
                        .version = "4.1 INTEL-16.0.0",
                    }, },
        };

        expectRenderers(api, renderers);

        AdapterList collected;
        for (auto const& adapter : detail::enumerateAdapters(api))
        {
            collected.push_back(adapter);
        }

        REQUIRE(collected.size() == 1u);
        REQUIRE(collected[0].id() == static_cast<std::uint32_t>(kCGLRendererIntelHD5000ID));
        REQUIRE(collected[0].name() == "Apple OpenGL Renderer (0x24500)");
        REQUIRE(collected[0].vendor() == Vendor::Intel);
    }

    SECTION("Returns empty range when CGLQueryRendererInfo fails")
    {
        EXPECT_CALL(api, queryRendererInfo(detail::kAllDisplaysMask, NotNull(), NotNull())).WillOnce(Return(kRendererErrorFailure));

        AdapterList collected;
        for (auto const& adapter : detail::enumerateAdapters(api))
        {
            collected.push_back(adapter);
        }
        REQUIRE(collected.empty());
    }

    SECTION("Releases renderer info when consumer stops iterating early")
    {
        std::vector<FakeRenderer> const renderers{
            FakeRenderer{
                         .properties = {{static_cast<std::int32_t>(kCGLRPRendererID), 0x01027F00}},
                         .strings = detail::RendererStrings{"Apple", "First GPU", "4.1"},
                         },
            FakeRenderer{
                         .properties = {{static_cast<std::int32_t>(kCGLRPRendererID), 0x01020400}},
                         .strings = detail::RendererStrings{"Apple Inc.", "Second GPU", "4.1"},
                         },
        };

        auto* const handle = const_cast<void*>(static_cast<void const*>(&renderers));
        EXPECT_CALL(api, queryRendererInfo(detail::kAllDisplaysMask, NotNull(), NotNull()))
            .WillOnce(
                [handle](std::uint32_t, detail::RendererInfoHandle* const outInfo, std::int32_t* const outCount)
                {
                    *outInfo = handle;
                    *outCount = 2;
                    return detail::kRendererErrorSuccess;
                });
        EXPECT_CALL(api, describeRenderer(handle, 0, _, NotNull()))
            .WillRepeatedly(
                [&renderers](detail::RendererInfoHandle, std::int32_t, std::int32_t const prop, std::int32_t* const outValue)
                {
                    auto const it = renderers[0].properties.find(prop);
                    if (it == renderers[0].properties.end())
                    {
                        return static_cast<detail::RendererError>(kCGLBadProperty);
                    }
                    *outValue = it->second;
                    return detail::kRendererErrorSuccess;
                });
        EXPECT_CALL(api, queryRendererStrings(0x01027F00u)).WillOnce(Return(renderers[0].strings));
        EXPECT_CALL(api, destroyRendererInfo(handle)).WillOnce(Return(detail::kRendererErrorSuccess));

        std::string firstName;
        for (auto const& adapter : detail::enumerateAdapters(api))
        {
            firstName = std::string{adapter.name()};
            break;
        }
        REQUIRE(firstName == "First GPU");
    }
}

TEST_CASE("Enumerate live AGL adapters and preserve current OpenGL context", "[morpheus.gfx.gl4.agl.adapter]")
{
    SECTION("Enumerates system renderers without leaving a stray current context")
    {
        CGLSetCurrentContext(nullptr);

        AdapterList adapters;
        for (auto const& adapter : enumerateAdapters())
        {
            REQUIRE(adapter.id() != 0u);
            REQUIRE_FALSE(adapter.name().empty());
            adapters.push_back(adapter);
        }

        REQUIRE_FALSE(adapters.empty());
        REQUIRE(CGLGetCurrentContext() == nullptr);
    }

    SECTION("Preserves an already active CGL context during RenderSystem::enumerateAdapters")
    {
        std::array<Context::PixelFormatAttribute, 6> const attributes{
            kCGLPFAOpenGLProfile,
            kCGLOGLPVersion_GL4_Core,
            kCGLPFAColorSize,
            24,
            kCGLPFADoubleBuffer,
            0,
        };

        auto activeContext = Context::create(attributes);
        REQUIRE(activeContext);
        auto previousContext = activeContext.value().enable();
        REQUIRE(previousContext);
        REQUIRE(CGLGetCurrentContext() == activeContext.value().getGL());

        AdapterList adapters;
        for (auto const& adapter : gl4::RenderSystem<gl4::GL4Traits>::enumerateAdapters())
        {
            adapters.push_back(adapter);
        }

        REQUIRE_FALSE(adapters.empty());
        REQUIRE(CGLGetCurrentContext() == activeContext.value().getGL());

        activeContext.value().disable();
        REQUIRE(CGLGetCurrentContext() == nullptr);
    }
}

} // namespace morpheus::gfx::gl4::agl
