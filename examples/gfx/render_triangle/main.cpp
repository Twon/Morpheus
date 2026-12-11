#include <morpheus/application/po/options.hpp>
#include <morpheus/application/try_catch.hpp>
#include <morpheus/core/conformance/print.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/gfx/platform/monitor.hpp>
#include <morpheus/gfx/platform/render_window.hpp>
#include <morpheus/vis/render_system_factory.hpp>
#include <morpheus/vis/tui.hpp>
#include <morpheus/vis/visualisation.hpp>

#include <boost/hana/integral_constant.hpp>
#include <boost/hana/length.hpp>

#include <iostream>
#include <optional>

using namespace morpheus;
using namespace morpheus::application::po;

// LCOV_EXCL_START
namespace
{

template <gfx::concepts::RenderSystem RenderSystem>
auto runVisualisation(gfx::WindowConfig const& windowConfig) -> int
{
    auto visualisation = vis::Visualisation<RenderSystem>::create(windowConfig);
    if (!visualisation)
    {
        conf::print::print("Failed to initialize {} visualisation: {}\n", RenderSystem::getGraphicsApi(), visualisation.error());
        std::cout.flush();
        return 1;
    }

    visualisation->run();
    return 0;
}

} // namespace

int main(int argc, char* argv[])
{
    int exitCode = 1;

    application::tryCatch(
        [&]
        {
            vis::VisualisationConfig visConfig;
            visConfig.windowConfig.windowName = "Morpheus Render Triangle";
            vis::RenderSystemFactory renderSystemFactory;

            if (auto const result = parseProgramOptions(argc,
                                                        argv,
                                                        HelpDocumentation{
                                                            "RenderTriangle",
                                                            "Cross-platform example demonstrating render system and window configuration via TUI.",
                                                            std::nullopt,
                                                        },
                                                        visConfig.windowConfig,
                                                        renderSystemFactory))
            {
                exitCode = result.value();
                return;
            }

            if constexpr (boost::hana::length(vis::RenderSystemFactory::availableAPIs()) == boost::hana::size_c<0>)
            {
                conf::print::print("No render systems are enabled in this build.\n");
                std::cout.flush();
                exitCode = 1;
                return;
            }
            else
            {
                visConfig.selectedApi = renderSystemFactory.getActiveAPI();

                auto const configured = vis::Tui::run(visConfig);
                if (!configured)
                {
                    conf::print::print("Visualisation configuration cancelled by user.\n");
                    exitCode = 0;
                    return;
                }

                for (auto const& monitor : gfx::enumerateMonitors())
                {
                    conf::print::print("Monitor: {}\n", monitor);
                    std::cout.flush();
                }

                conf::print::print("Setting up Visualisation with {} render system...\n", configured->renderSystemName);
                if (configured->windowConfig.monitor)
                {
                    conf::print::print("Target Monitor: {}\n", *configured->windowConfig.monitor);
                }
                conf::print::print("Configured Window: '{}' ({}x{}) @ ({}, {})\n",
                                   configured->windowConfig.windowName,
                                   configured->windowConfig.width,
                                   configured->windowConfig.height,
                                   configured->windowConfig.startX,
                                   configured->windowConfig.startY);
                std::cout.flush();

                bool const matched = vis::RenderSystemFactory::visit(configured->selectedApi,
                                                                     [&](auto const renderSystemType)
                                                                     {
                                                                         using RenderSystem = typename decltype(renderSystemType)::type;
                                                                         exitCode = runVisualisation<RenderSystem>(configured->windowConfig);
                                                                     });
                if (!matched)
                {
                    conf::print::print("Selected render system '{}' is not available on this platform.\n", configured->renderSystemName);
                    exitCode = 1;
                }
            }
        });

    return exitCode;
}
// LCOV_EXCL_STOP
