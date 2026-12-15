#include <morpheus/application/po/options.hpp>
#include <morpheus/core/conformance/print.hpp>
#include <morpheus/gfx/metal/render_system.hpp>
#include <morpheus/gfx/platform/window_loop.hpp>

#include <iostream>
#include <optional>

using namespace morpheus;
using namespace morpheus::application::po;

// LCOV_EXCL_START
int main(int argc, char* argv[])
{
    gfx::metal::RenderWindow::Config config;

    if (auto const result = parseProgramOptions(argc,
                                                argv,
                                                HelpDocumentation{
                                                    "MacOSWindow",
                                                    "Minimal example creating a window with the Metal render system.",
                                                    std::nullopt,
                                                },
                                                config))
    {
        return result.value();
    }

    auto renderSystem = gfx::metal::RenderSystem::create();
    if (!renderSystem)
    {
        conf::print::print("Failed to initialize Metal render system: {}\n", renderSystem.error());
        std::cout.flush();
        return 1;
    }

    auto window = renderSystem->createWindow(config);
    if (!window)
    {
        conf::print::print("Failed to create Metal render window: {}\n", window.error());
        std::cout.flush();
        return 1;
    }

    gfx::WindowLoop loop;
    (void)loop.addWindow(*window);
    loop.run();
    return 0;
}
// LCOV_EXCL_STOP
