#include <morpheus/application/po/options.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/vis/render_system_factory.hpp>

#include <catch2/catch_all.hpp>

#include <array>
#include <string_view>

namespace morpheus::vis
{

TEST_CASE("Test RenderSystem Factory command line options", "[morpheus.vis.render_system_factory]")
{
    SECTION("Ensure valid value parse correctly")
    {
        auto const getAPI = [](std::string_view param)
        {
            using namespace morpheus::application::po;
            RenderSystemFactory renderSystemFactory;
            std::array cliOptions = {"dummyProgram.exe", "--render-system", param.data()};
            auto const result = application::po::parseProgramOptions(cliOptions, application::po::HelpDocumentation(), renderSystemFactory);
            REQUIRE(!result);
            return renderSystemFactory.getActiveAPI();
        };

        REQUIRE(getAPI("Metal") == API::Metal);
        REQUIRE(getAPI("D3D12") == API::D3D12);
        REQUIRE(getAPI("OpenGL4") == API::OpenGL4);
        REQUIRE(getAPI("Vulkan") == API::Vulkan);
    }
}

TEST_CASE("Test RenderSystems mean the RenderSystems concept", "[morpheus.vis.render_system_factory.concepts]")
{
    SECTION("Ensure valid value parse correctly")
    {
        boost::hana::for_each(RenderSystemFactory::availableAPIs(),
                              [&](auto const& pair)
                              {
                                  auto const value = boost::hana::second(pair);
                                  using RenderSystem = typename decltype(value)::type;
                                  STATIC_REQUIRE(gfx::concepts::RenderSystem<RenderSystem>);
                              });
    }

    SECTION("Ensure all enabled render systems are registered")
    {
        constexpr auto apis = RenderSystemFactory::availableAPIs();
#if (MORPHEUS_RENDER_SYSTEM_METAL)
        STATIC_REQUIRE(boost::hana::contains(apis, RenderSystemType<API::Metal>));
#endif
#if (MORPHEUS_RENDER_SYSTEM_DIRECT_X12)
        STATIC_REQUIRE(boost::hana::contains(apis, RenderSystemType<API::D3D12>));
#endif
#if (MORPHEUS_RENDER_SYSTEM_OPENGL4)
        STATIC_REQUIRE(boost::hana::contains(apis, RenderSystemType<API::OpenGL4>));
#endif
#if (MORPHEUS_RENDER_SYSTEM_VULKAN)
        STATIC_REQUIRE(boost::hana::contains(apis, RenderSystemType<API::Vulkan>));
#endif
    }

    SECTION("Visit dispatches every compiled API and rejects unavailable APIs")
    {
        boost::hana::for_each(RenderSystemFactory::availableAPIs(),
                              [](auto const& pair)
                              {
                                  auto const key = boost::hana::first(pair);
                                  auto const expectedValue = boost::hana::second(pair);
                                  using KeyType = typename decltype(key)::type;
                                  using ExpectedRenderSystem = typename decltype(expectedValue)::type;

                                  bool invoked = false;
                                  bool const matched = RenderSystemFactory::visit(KeyType::value,
                                                                                  [&](auto const rsType)
                                                                                  {
                                                                                      using VisitedRenderSystem = typename decltype(rsType)::type;
                                                                                      invoked = true;
                                                                                      REQUIRE(VisitedRenderSystem::getGraphicsApi() ==
                                                                                              ExpectedRenderSystem::getGraphicsApi());
                                                                                  });
                                  REQUIRE(matched);
                                  REQUIRE(invoked);
                              });

        bool invokedUnknown = false;
        REQUIRE_FALSE(RenderSystemFactory::visit(static_cast<API>(999u), [&](auto const) { invokedUnknown = true; }));
        REQUIRE_FALSE(invokedUnknown);
    }
}

} // namespace morpheus::vis
