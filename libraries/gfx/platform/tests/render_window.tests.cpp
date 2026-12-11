#include "morpheus/application/po/options.hpp"
#include "morpheus/application/version.hpp"
#include "morpheus/gfx/platform/render_window.hpp"
#include "morpheus/logging.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace morpheus::gfx
{

TEST_CASE_METHOD(LoggingFixture, "Test parsing of WindowConfig options", "[morpheus.gfx.window_config.add_options]")
{
    // clang-format off
    std::array cliOptions = {
        "dummyProgram.exe",
        "--window-name", "Test Window",
        "--width", "400",
        "--height", "300",
        "--colour-depth", "64",
        "--start-x", "101",
        "--start-y", "102",
        "--full-screen", "true",
        "--visible", "true"
    };
    // clang-format on
    WindowConfig config;
    auto const result = application::po::parseProgramOptions(cliOptions, application::po::HelpDocumentation{}, config);
    REQUIRE(!result);

    REQUIRE(config.windowName == "Test Window");
    REQUIRE(config.width == 400);
    REQUIRE(config.height == 300);
    REQUIRE(config.colourDepth == 64);
    REQUIRE(config.startX == 101);
    REQUIRE(config.startY == 102);
    REQUIRE(config.fullScreen == true);
    REQUIRE(config.visible == true);
    REQUIRE_FALSE(config.monitor.has_value());

    SECTION("Uses WindowConfig defaults when optional CLI arguments are omitted")
    {
        std::array const emptyCliOptions = {"dummyProgram.exe"};
        WindowConfig defaultConfig;
        defaultConfig.windowName = "Custom Default";
        auto const defaultResult = application::po::parseProgramOptions(emptyCliOptions, application::po::HelpDocumentation{}, defaultConfig);
        REQUIRE(!defaultResult);
        REQUIRE(defaultConfig.windowName == "Custom Default");
        REQUIRE(defaultConfig.width == 800);
        REQUIRE(defaultConfig.height == 600);
        REQUIRE(defaultConfig.colourDepth == 32);
        REQUIRE(defaultConfig.startX == 0);
        REQUIRE(defaultConfig.startY == 0);
        REQUIRE_FALSE(defaultConfig.fullScreen);
        REQUIRE(defaultConfig.visible);
    }

    SECTION("Parses optional --monitor CLI argument")
    {
        // clang-format off
        std::array monitorCliOptions = {
            "dummyProgram.exe",
            "--window-name", "Monitor Window",
            "--width", "1280",
            "--height", "720",
            "--colour-depth", "32",
            "--monitor", "Display 2"
        };
        // clang-format on
        WindowConfig monitorConfig;
        auto const monitorResult = application::po::parseProgramOptions(monitorCliOptions, application::po::HelpDocumentation{}, monitorConfig);
        REQUIRE(!monitorResult);
        REQUIRE(monitorConfig.monitor.has_value());
        REQUIRE(monitorConfig.monitor->name() == "Display 2");
    }

    SECTION("Lists available monitors in --monitor help description and resolves live bounds")
    {
        Monitor const primary{"Display 1", 0, 0, 2560, 1440, true};
        Monitor const secondary{"Display 2", -1920, 100, 1920, 1080, false};
        std::array const monitors{primary, secondary};

        REQUIRE(formatMonitorOptionDescription({}).find("no active monitors detected") != std::string::npos);

        boost::program_options::options_description desc("Window Options");
        WindowConfig monitorConfig;
        monitorConfig.addOptions(desc, monitors);

        auto const& monitorDescription = desc.find("monitor", false).description();
        REQUIRE(monitorDescription.find(conf::fmt::format("{:h}", primary)) != std::string::npos);
        REQUIRE(monitorDescription.find(conf::fmt::format("{:h}", secondary)) != std::string::npos);

        // clang-format off
        std::array cliArgs = {
            "dummyProgram.exe",
            "--window-name", "Monitor Window",
            "--width", "1280",
            "--height", "720",
            "--colour-depth", "32",
            "--monitor", "Display 2"
        };
        // clang-format on
        boost::program_options::variables_map vm;
        boost::program_options::store(boost::program_options::parse_command_line(static_cast<int>(cliArgs.size()), cliArgs.data(), desc), vm);
        boost::program_options::notify(vm);

        REQUIRE(monitorConfig.monitor == secondary);
    }
}

TEST_CASE_METHOD(LoggingFixture, "Test construction of a render window via a config", "[morpheus.gfx.window_config.add_options]")
{
    WindowConfig config;
    Monitor const targetMonitor{"Display 2", -1920, 0, 1920, 1080, false};
    config.monitor = targetMonitor;
    RenderWindow const window(config);

    REQUIRE(window.name() == "MorpheusWindow");
    REQUIRE(window.width() == 800);
    REQUIRE(window.height() == 600);
    REQUIRE(window.colourDepth() == 32);
    REQUIRE(window.startX() == 0);
    REQUIRE(window.startY() == 0);
    REQUIRE(window.fullScreen() == false);
    REQUIRE(window.monitor() == targetMonitor);
}

TEST_CASE("Moving a RenderWindow resets the moved-from base geometry and state", "[morpheus.gfx.render_window.move]")
{
    WindowConfig config;
    config.windowName = "Moved Window";
    config.width = 640;
    config.height = 480;
    config.colourDepth = 32;
    config.startX = 12;
    config.startY = 34;
    config.fullScreen = true;
    config.monitor = Monitor{"Display 1", 0, 0, 1920, 1080, true};

    RenderWindow source(config);
    RenderWindow moved(std::move(source));

    REQUIRE(moved.name() == "Moved Window");
    REQUIRE(moved.width() == 640);
    REQUIRE(moved.height() == 480);
    REQUIRE(moved.colourDepth() == 32);
    REQUIRE(moved.startX() == 12);
    REQUIRE(moved.startY() == 34);
    REQUIRE(moved.fullScreen() == true);
    REQUIRE(moved.monitor() == config.monitor);

    REQUIRE(source.width() == 0);
    REQUIRE(source.height() == 0);
    REQUIRE(source.colourDepth() == 0);
    REQUIRE(source.startX() == 0);
    REQUIRE(source.startY() == 0);
    REQUIRE(source.refreshRate() == 0);
    REQUIRE_FALSE(source.fullScreen());
    REQUIRE_FALSE(source.monitor().has_value());

    // Self-move-assignment preserves state
    auto& selfRef = moved;
    moved = std::move(selfRef);
    REQUIRE(moved.width() == 640);
    REQUIRE(moved.height() == 480);

    // Move-assignment transfers state and resets the source
    RenderWindow assigned;
    assigned = std::move(moved);
    REQUIRE(assigned.name() == "Moved Window");
    REQUIRE(assigned.width() == 640);
    REQUIRE(assigned.height() == 480);
    REQUIRE(assigned.colourDepth() == 32);
    REQUIRE(assigned.startX() == 12);
    REQUIRE(assigned.startY() == 34);
    REQUIRE(assigned.fullScreen() == true);
    REQUIRE(assigned.monitor() == config.monitor);

    REQUIRE(moved.width() == 0);
    REQUIRE(moved.height() == 0);
    REQUIRE(moved.colourDepth() == 0);
    REQUIRE(moved.startX() == 0);
    REQUIRE(moved.startY() == 0);
    REQUIRE(moved.refreshRate() == 0);
    REQUIRE_FALSE(moved.fullScreen());
    REQUIRE_FALSE(moved.monitor().has_value());
}

TEST_CASE("Test resolveMonitor matches requested monitor or falls back to primary", "[morpheus.gfx.render_window.monitor]")
{
    Monitor const primary{"Display 1", 0, 0, 2560, 1440, true};
    Monitor const secondary{"Display 2", -1920, 100, 1920, 1080, false};
    std::array const monitors{secondary, primary};

    SECTION("Unset request resolves to primary monitor")
    {
        auto const resolved = resolveMonitor(std::nullopt, monitors);
        REQUIRE(resolved == primary);
    }

    SECTION("Unset request falls back to first monitor when none is marked primary")
    {
        std::array const noPrimary{secondary};
        auto const resolved = resolveMonitor(std::nullopt, noPrimary);
        REQUIRE(resolved == secondary);
    }

    SECTION("Unset request returns nullopt when monitor list is empty")
    {
        auto const resolved = resolveMonitor(std::nullopt, {});
        REQUIRE_FALSE(resolved.has_value());
    }

    SECTION("Name-only requested monitor resolves live monitor bounds")
    {
        Monitor const nameOnly{"Display 2", 0, 0, 0, 0, false};
        auto const resolved = resolveMonitor(nameOnly, monitors);
        REQUIRE(resolved == secondary);
    }

    SECTION("Explicitly bounded monitor not in live list is preserved")
    {
        Monitor const virtualMon{"Virtual 3", 2560, 0, 1280, 720, false};
        auto const resolved = resolveMonitor(virtualMon, monitors);
        REQUIRE(resolved == virtualMon);
    }

    SECTION("Unknown name-only monitor returns nullopt")
    {
        Monitor const unknown{"Missing", 0, 0, 0, 0, false};
        auto const resolved = resolveMonitor(unknown, monitors);
        REQUIRE_FALSE(resolved.has_value());
    }
}

TEST_CASE("Test calculateWindowRect places and clamps windows on target monitor", "[morpheus.gfx.render_window.monitor]")
{
    Monitor const secondary{"Display 2", -1920, 100, 1920, 1080, false};

    SECTION("Offsets windowed placement relative to secondary monitor with negative origin")
    {
        WindowConfig config;
        config.width = 800;
        config.height = 600;
        config.startX = 50;
        config.startY = 80;
        config.fullScreen = false;

        auto const rect = calculateWindowRect(config, secondary);
        REQUIRE(rect == WindowRect{-1870, 180, 800, 600});
    }

    SECTION("Clamps window offset so window remains within target monitor bounds")
    {
        WindowConfig config;
        config.width = 800;
        config.height = 600;
        config.startX = 1500;
        config.startY = 900;
        config.fullScreen = false;

        auto const rect = calculateWindowRect(config, secondary);
        REQUIRE(rect == WindowRect{-800, 580, 800, 600});
    }

    SECTION("Clamps oversized window dimensions to target monitor size")
    {
        WindowConfig config;
        config.width = 3840;
        config.height = 2160;
        config.startX = 100;
        config.startY = 100;
        config.fullScreen = false;

        auto const rect = calculateWindowRect(config, secondary);
        REQUIRE(rect == WindowRect{-1920, 100, 1920, 1080});
    }

    SECTION("Fullscreen window anchors to target monitor origin")
    {
        WindowConfig config;
        config.width = 1920;
        config.height = 1080;
        config.startX = 200;
        config.startY = 300;
        config.fullScreen = true;

        auto const rect = calculateWindowRect(config, secondary);
        REQUIRE(rect == WindowRect{-1920, 100, 1920, 1080});
    }

    SECTION("No monitor uses config coordinates directly")
    {
        WindowConfig config;
        config.width = 800;
        config.height = 600;
        config.startX = 10;
        config.startY = 20;
        config.fullScreen = false;

        REQUIRE(calculateWindowRect(config, std::nullopt) == WindowRect{10, 20, 800, 600});

        config.fullScreen = true;
        REQUIRE(calculateWindowRect(config, std::nullopt) == WindowRect{0, 0, 800, 600});
    }
}

} // namespace morpheus::gfx
