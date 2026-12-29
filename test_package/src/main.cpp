#include <morpheus/application/application.hpp>
#include <morpheus/application/po/options.hpp>
#include <morpheus/application/try_catch.hpp>
#include <morpheus/core/base/debugging.hpp>
#include <morpheus/core/conformance/print.hpp>
#include <morpheus/core/serialisation/json_reader.hpp>
#include <morpheus/core/serialisation/json_writer.hpp>
#if defined(MORPHEUS_TEST_PACKAGE_WITH_GFX)
    #include <morpheus/gfx/platform/concepts/render_system.hpp>
    #include <morpheus/gfx/platform/monitor.hpp>
    #include <morpheus/gfx/platform/vendor.hpp>
    #include <morpheus/vis/render_system_factory.hpp>
    #include <morpheus/vis/tui.hpp>
    #include <morpheus/vis/visualisation.hpp>
#endif

#include <array>
#include <cstdlib>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char* argv[])
{
    int exitCode = EXIT_SUCCESS;

    morpheus::application::tryCatch(
        [&]
        {
            // Verify morpheus::core headers and compiled library symbols.
            auto const debuggerPresent = morpheus::is_debugger_present();
            morpheus::conf::print::print("Morpheus Conan test_package (debugger={})\n", debuggerPresent);

            std::stringstream buffer;
            {
                morpheus::serialisation::JsonWriter writer(buffer);
                writer.beginComposite();
                writer.beginValue("value");
                writer.write(42);
                writer.endValue();
                writer.endComposite();
            }

            {
                morpheus::serialisation::JsonReader reader(buffer);
                reader.beginComposite();
                reader.beginValue("value");
                auto const value = reader.read<int>();
                reader.endValue();
                reader.endComposite();
                if (value != 42)
                {
                    exitCode = EXIT_FAILURE;
                    return;
                }
            }

            // Verify morpheus::application.
            morpheus::application::Application const app(argc, argv);
            (void)app.getConfig();

#if defined(MORPHEUS_TEST_PACKAGE_WITH_GFX)
            // Verify morpheus::gfx::platform.
            auto const vendor = morpheus::gfx::vendorFromPciId(0x106B);
            if (!vendor || *vendor != morpheus::gfx::Vendor::Apple)
            {
                exitCode = EXIT_FAILURE;
                return;
            }

            // Verify morpheus::vis and enabled render systems.
            morpheus::vis::RenderSystemFactory factory;
            std::array cliOptions = {"morpheus_test_package", "--render-system", "Vulkan"};
            auto const parseResult = morpheus::application::po::parseProgramOptions(cliOptions, morpheus::application::po::HelpDocumentation{}, factory);
            if (parseResult || factory.getActiveAPI() != morpheus::vis::API::Vulkan)
            {
                exitCode = EXIT_FAILURE;
                return;
            }

            boost::hana::for_each(morpheus::vis::RenderSystemFactory::availableAPIs(),
                                  [](auto const& pair)
                                  {
                                      auto const value = boost::hana::second(pair);
                                      using RenderSystem = typename decltype(value)::type;
                                      static_assert(morpheus::gfx::concepts::RenderSystem<RenderSystem>);
                                  });

            // Verify morpheus::vis::Tui (exercises FTXUI linkage in headless mode).
            morpheus::vis::TuiBackend backend;
            backend.queryRenderSystems = []
            {
                return std::vector<morpheus::vis::RenderSystemInfo>{
                    {morpheus::vis::API::Vulkan, "Vulkan", "Headless test backend"},
                };
            };
            backend.queryMonitors = []
            {
                return std::vector<morpheus::gfx::Monitor>{
                    morpheus::gfx::Monitor{"Test Monitor", 0, 0, 1920, 1080, true},
                };
            };
            backend.queryAdapters = [](morpheus::vis::API, morpheus::gfx::Monitor const&)
            {
                return std::vector<morpheus::vis::HardwareAdapterInfo>{
                    {"Test Adapter", "Headless", {{1920, 1080, 32, 60}}},
                };
            };

            morpheus::vis::Tui tui({}, std::move(backend));
            auto const rendered = tui.render(80, 24);
            if (rendered.empty())
            {
                exitCode = EXIT_FAILURE;
                return;
            }
#endif
        });

    return exitCode;
}
