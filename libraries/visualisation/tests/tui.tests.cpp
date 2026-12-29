#include <morpheus/gfx/platform/adapter.hpp>
#include <morpheus/vis/render_system_factory.hpp>
#include <morpheus/vis/tui.hpp>
#include <morpheus/vis/visualisation.hpp>

#include <catch2/catch_all.hpp>

#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morpheus::vis
{

namespace
{

auto makeAllApisBackend(bool const withMockAdapters = false) -> TuiBackend
{
    TuiBackend backend;
    backend.queryRenderSystems = []
    {
        return std::vector<RenderSystemInfo>{
            { API::Vulkan,      "Vulkan",        "Khronos Vulkan API"},
            {API::OpenGL4,    "OpenGL 4",         "OpenGL 4 Core API"},
            {  API::Metal,       "Metal",           "Apple Metal API"},
            {  API::D3D12, "Direct3D 12", "Microsoft Direct3D 12 API"},
        };
    };

    if (withMockAdapters)
    {
        backend.queryMonitors = []
        {
            return std::vector<gfx::Monitor>{
                gfx::Monitor{"Display 1",     0, 0, 2560, 1440,  true},
                gfx::Monitor{"Display 2", -1280, 0, 1280,  720, false},
            };
        };

        backend.queryAdapters = [](API const, gfx::Monitor const& monitor)
        {
            if (monitor.name() == "Display 2")
            {
                return std::vector<HardwareAdapterInfo>{
                    {
                     "Primary Mock GPU",        "Discrete GPU | 16 GB VRAM",
                     {
                     gfx::VideoMode{1280, 720, 32, 60},
                     gfx::VideoMode{800, 600, 32, 60},
                     }, },
                    {
                     "Secondary Mock GPU", "Integrated GPU | No custom modes",
                     {},
                     },
                };
            }

            return std::vector<HardwareAdapterInfo>{
                {
                 "Primary Mock GPU",        "Discrete GPU | 16 GB VRAM",
                 {
                 gfx::VideoMode{1920, 1080, 32, 60},
                 gfx::VideoMode{1280, 720, 24, 120},
                 gfx::VideoMode{800, 600, 16, 144},
                 }, },
                {
                 "Secondary Mock GPU", "Integrated GPU | No custom modes",
                 {},
                 },
            };
        };
    }

    return backend;
}

void clearAndType(Tui& tui, std::size_t const charsToDelete, std::string_view const replacement)
{
    for (std::size_t i = 0; i < charsToDelete; ++i)
    {
        tui.sendKey(TuiKey::ArrowRight);
    }
    for (std::size_t i = 0; i < charsToDelete; ++i)
    {
        tui.sendKey(TuiKey::Backspace);
    }
    tui.sendText(replacement);
}

} // namespace

TEST_CASE("Test VisualisationConfig default and custom configuration", "[morpheus.vis.config]")
{
    SECTION("Default configuration has expected values")
    {
        VisualisationConfig config;
        REQUIRE(config.windowConfig.windowName == "MorpheusWindow");
        REQUIRE(config.windowConfig.width == 800);
        REQUIRE(config.windowConfig.height == 600);
        REQUIRE(config.windowConfig.colourDepth == 32);
        REQUIRE(!config.windowConfig.fullScreen);
        REQUIRE(config.windowConfig.visible);
        REQUIRE(config.vsync);
        REQUIRE(config.msaaSamples == 1);
        REQUIRE(config.targetFps == 60);
    }

    SECTION("Custom configuration updates appropriately")
    {
        VisualisationConfig config;
        config.selectedApi = API::Metal;
        config.renderSystemName = "Metal";
        config.windowConfig.windowName = "Custom Viewer";
        config.windowConfig.width = 1920;
        config.windowConfig.height = 1080;
        config.windowConfig.fullScreen = true;
        config.msaaSamples = 4;
        config.vsync = true;
        config.targetFps = 120;
        config.enableValidationLayers = true;

        REQUIRE(config.selectedApi == API::Metal);
        REQUIRE(config.windowConfig.windowName == "Custom Viewer");
        REQUIRE(config.windowConfig.width == 1920);
        REQUIRE(config.windowConfig.height == 1080);
        REQUIRE(config.windowConfig.fullScreen);
        REQUIRE(config.msaaSamples == 4);
        REQUIRE(config.targetFps == 120);
        REQUIRE(config.enableValidationLayers);
    }
}

TEST_CASE("Test available rendering APIs query", "[morpheus.vis.render_system_factory]")
{
    SECTION("Querying available APIs info returns valid values")
    {
        std::size_t count = 0;
        boost::hana::for_each(RenderSystemFactory::availableAPIs(),
                              [&](auto const& pair)
                              {
                                  auto value = boost::hana::second(pair);
                                  using RenderSystem = typename decltype(value)::type;
                                  REQUIRE(!RenderSystem::getGraphicsApi().empty());
                                  REQUIRE(!RenderSystem::getGraphicsApiDescription().empty());
                                  ++count;
                              });

        REQUIRE(count > 0);
    }
}

namespace
{

template <typename T>
concept ExposesRenderSystem = requires(T v) { v.renderSystem(); };

template <typename T>
concept ExposesWindow = requires(T v) { v.window(); };

struct StubWindow : gfx::RenderWindow
{
    using WindowHandle = void*;
    using Config = gfx::WindowConfig;

    explicit StubWindow() = default;
    explicit StubWindow(StubWindow const&) = delete;
    auto operator=(StubWindow const&) -> StubWindow& = delete;
    explicit StubWindow(StubWindow&&) noexcept = default;
    auto operator=(StubWindow&&) noexcept -> StubWindow& = default;
    ~StubWindow() = default;

    [[nodiscard]] auto visible() const noexcept -> bool { return false; }
    [[nodiscard]] auto hasFocus() const noexcept -> bool { return false; }
    [[nodiscard]] auto backingScaleFactor() const noexcept -> double { return 1.0; }
    [[nodiscard]] auto drawableWidth() const noexcept -> std::uint32_t { return width(); }
    [[nodiscard]] auto drawableHeight() const noexcept -> std::uint32_t { return height(); }
    [[nodiscard]] auto getHandle() const noexcept -> WindowHandle { return nullptr; }
    auto show() -> void {}
    auto resize() -> void {}
    auto close() noexcept -> void {}
};

struct StubRenderSystem
{
    using Window = StubWindow;
    using Adapter = gfx::Adapter<std::string>;

    [[nodiscard]] static constexpr auto getGraphicsApi() noexcept -> std::string_view { return "Stub"; }
    [[nodiscard]] static constexpr auto getGraphicsApiDescription() noexcept -> std::string_view { return "Stub test backend"; }
    [[nodiscard]] static auto enumerateAdapters() -> std::vector<Adapter> { return {}; }
    [[nodiscard]] static auto create() -> conf::exp::expected<StubRenderSystem, std::string> { return StubRenderSystem{}; }
    [[nodiscard]] static auto createWindow(gfx::WindowConfig const&) -> conf::exp::expected<Window, std::string>
    {
        return conf::exp::expected<Window, std::string>(Window{});
    }
    [[nodiscard]] static auto attachWindow(Window::WindowHandle const handle, gfx::WindowConfig const&) -> conf::exp::expected<Window, std::string>
    {
        if (handle == nullptr)
        {
            return conf::exp::unexpected(std::string("simulated null external handle failure"));
        }
        return conf::exp::expected<Window, std::string>(Window{});
    }
};

struct FailingRenderSystem
{
    using Window = StubWindow;
    using Adapter = gfx::Adapter<std::string>;

    [[nodiscard]] static constexpr auto getGraphicsApi() noexcept -> std::string_view { return "Failing"; }
    [[nodiscard]] static constexpr auto getGraphicsApiDescription() noexcept -> std::string_view { return "Failing test backend"; }
    [[nodiscard]] static auto enumerateAdapters() -> std::vector<Adapter> { return {}; }
    [[nodiscard]] static auto create() -> conf::exp::expected<FailingRenderSystem, std::string>
    {
        return conf::exp::unexpected(std::string("simulated render system failure"));
    }
    [[nodiscard]] static auto createWindow(gfx::WindowConfig const&) -> conf::exp::expected<Window, std::string>
    {
        return conf::exp::unexpected(std::string("simulated window failure"));
    }
    [[nodiscard]] static auto attachWindow(Window::WindowHandle, gfx::WindowConfig const&) -> conf::exp::expected<Window, std::string>
    {
        return conf::exp::unexpected(std::string("simulated window failure"));
    }
};

} // namespace

TEST_CASE("Test Visualisation facade encapsulates render system and window creation", "[morpheus.vis.visualisation]")
{
    SECTION("Visualisation::create(config) creates render system and propagates errors")
    {
        STATIC_REQUIRE(gfx::concepts::RenderSystem<StubRenderSystem>);
        auto succeeded = Visualisation<StubRenderSystem>::create(gfx::WindowConfig{});
        REQUIRE(succeeded.has_value());
        REQUIRE(succeeded->windowCount() == 1u);
        succeeded->run();
        StubWindow{}.close();

        // Multi-window creation and dynamic addWindow/attachWindow
        gfx::WindowConfig primaryConfig;
        primaryConfig.windowName = "Primary";
        gfx::WindowConfig secondaryConfig;
        secondaryConfig.windowName = "Secondary";
        std::array<gfx::WindowConfig, 2> const multiConfigs{primaryConfig, secondaryConfig};
        auto multiVis = Visualisation<StubRenderSystem>::createWindows(multiConfigs);
        REQUIRE(multiVis.has_value());
        REQUIRE(multiVis->windowCount() == 2u);
        gfx::WindowConfig thirdConfig;
        thirdConfig.windowName = "Third";
        auto addedIdx = multiVis->addWindow(thirdConfig);
        REQUIRE(addedIdx.has_value());
        REQUIRE(*addedIdx == 2u);
        REQUIRE(multiVis->windowCount() == 3u);
        int dummyExternal = 0;
        auto attachedIdx = multiVis->attachWindow(static_cast<StubRenderSystem::Window::WindowHandle>(&dummyExternal));
        REQUIRE(attachedIdx.has_value());
        REQUIRE(*attachedIdx == 3u);
        REQUIRE(multiVis->windowCount() == 4u);
        REQUIRE(multiVis->setWindowUpdateCallback(0u, Visualisation<StubRenderSystem>::UpdateCallback{}));
        REQUIRE_FALSE(multiVis->setWindowUpdateCallback(99u, Visualisation<StubRenderSystem>::UpdateCallback{}));
        multiVis->run();

        auto emptyVis = Visualisation<StubRenderSystem>::createWindows({});
        REQUIRE(emptyVis.has_value());
        REQUIRE(emptyVis->windowCount() == 0u);
        REQUIRE(emptyVis->addWindow().has_value());
        REQUIRE(emptyVis->windowCount() == 1u);

        // Empty-brace second argument selects the WindowConfig overload cleanly.
        auto defaultConfigVis = Visualisation<StubRenderSystem>::create(StubRenderSystem{}, {});
        REQUIRE(defaultConfigVis.has_value());

        int dummyNativeWindow = 0;
        auto externalVis = Visualisation<StubRenderSystem>::attach(StubRenderSystem{}, static_cast<StubRenderSystem::Window::WindowHandle>(&dummyNativeWindow));
        REQUIRE(externalVis.has_value());

        auto nullExternalVis = Visualisation<StubRenderSystem>::attach(StubRenderSystem{}, StubRenderSystem::Window::WindowHandle{nullptr});
        REQUIRE_FALSE(nullExternalVis.has_value());
        REQUIRE(nullExternalVis.error() == "simulated null external handle failure");

        STATIC_REQUIRE(gfx::concepts::RenderSystem<FailingRenderSystem>);
        auto failed = Visualisation<FailingRenderSystem>::create(gfx::WindowConfig{});
        REQUIRE_FALSE(failed.has_value());
        REQUIRE(failed.error() == "simulated render system failure");

        auto failedWindow = Visualisation<FailingRenderSystem>::create(FailingRenderSystem{}, gfx::WindowConfig{});
        REQUIRE_FALSE(failedWindow.has_value());
        REQUIRE(failedWindow.error() == "simulated window failure");

        std::array<gfx::WindowConfig, 2> const failingConfigs{};
        auto failedMulti = Visualisation<FailingRenderSystem>::createWindows(FailingRenderSystem{}, failingConfigs);
        REQUIRE_FALSE(failedMulti.has_value());
        REQUIRE(failedMulti.error() == "simulated window failure");

        auto emptyFailingVis = Visualisation<FailingRenderSystem>::createWindows(FailingRenderSystem{}, {});
        REQUIRE(emptyFailingVis.has_value());
        REQUIRE(emptyFailingVis->windowCount() == 0u);
        auto addFailed = emptyFailingVis->addWindow();
        REQUIRE_FALSE(addFailed.has_value());
        REQUIRE(addFailed.error() == "simulated window failure");
        auto attachFailed = emptyFailingVis->attachWindow(nullptr);
        REQUIRE_FALSE(attachFailed.has_value());
        REQUIRE(attachFailed.error() == "simulated window failure");
    }

    SECTION("Visualisation hides internal render system and window details")
    {
#if (MORPHEUS_RENDER_SYSTEM_METAL)
        STATIC_REQUIRE_FALSE(ExposesRenderSystem<Visualisation<gfx::metal::RenderSystem>>);
        STATIC_REQUIRE_FALSE(ExposesWindow<Visualisation<gfx::metal::RenderSystem>>);
        STATIC_REQUIRE_FALSE(std::is_convertible_v<Visualisation<gfx::metal::RenderSystem>&&, Visualisation<gfx::metal::RenderSystem>>);

        gfx::WindowConfig metalConfig;
        metalConfig.windowName = "Visualisation Metal Window";
        metalConfig.width = 240u;
        metalConfig.height = 160u;
        metalConfig.visible = false;
        metalConfig.fullScreen = false;

        if (!gfx::metal::RenderSystem::enumerateAdapters().empty())
        {
            auto metalVis = Visualisation<gfx::metal::RenderSystem>::create(gfx::metal::RenderSystem{}, metalConfig);
            REQUIRE(metalVis.has_value());

            auto metalDefaultVis = Visualisation<gfx::metal::RenderSystem>::create(metalConfig);
            REQUIRE(metalDefaultVis.has_value());
        }
        else
        {
            auto metalVis = Visualisation<gfx::metal::RenderSystem>::create(gfx::metal::RenderSystem{}, metalConfig);
            REQUIRE_FALSE(metalVis.has_value());
        }

        gfx::WindowConfig badMonitorConfig = metalConfig;
        badMonitorConfig.monitor = gfx::Monitor{"NonExistentVisualisationDisplay", 0, 0, 800, 600, false};
        auto failedVis = Visualisation<gfx::metal::RenderSystem>::create(gfx::metal::RenderSystem{}, badMonitorConfig);
        REQUIRE_FALSE(failedVis.has_value());
#endif
#if (MORPHEUS_RENDER_SYSTEM_VULKAN)
        STATIC_REQUIRE_FALSE(ExposesRenderSystem<Visualisation<gfx::vulkan::RenderSystem>>);
        STATIC_REQUIRE_FALSE(ExposesWindow<Visualisation<gfx::vulkan::RenderSystem>>);

        bool const hasDisplay =
    #if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
            std::getenv("DISPLAY") != nullptr;
    #else
            true;
    #endif
        if (hasDisplay)
        {
            if (auto const adapters = gfx::vulkan::RenderSystem::enumerateAdapters(); !adapters.empty())
            {
                auto renderSystem = gfx::vulkan::RenderSystem::create(adapters.front());
                REQUIRE(renderSystem.has_value());

                gfx::WindowConfig vulkanConfig;
                vulkanConfig.windowName = "Visualisation Vulkan Window";
                vulkanConfig.width = 240u;
                vulkanConfig.height = 160u;
                vulkanConfig.visible = false;
                vulkanConfig.fullScreen = false;

                auto vulkanVis = Visualisation<gfx::vulkan::RenderSystem>::create(std::move(renderSystem).value(), vulkanConfig);
                REQUIRE(vulkanVis.has_value());

                auto vulkanDefaultVis = Visualisation<gfx::vulkan::RenderSystem>::create(vulkanConfig);
                REQUIRE(vulkanDefaultVis.has_value());
            }
        }
#endif
#if (MORPHEUS_RENDER_SYSTEM_OPENGL4)
        STATIC_REQUIRE_FALSE(ExposesRenderSystem<Visualisation<gfx::gl4::RenderSystem<gfx::gl4::GL4Traits>>>);
        STATIC_REQUIRE_FALSE(ExposesWindow<Visualisation<gfx::gl4::RenderSystem<gfx::gl4::GL4Traits>>>);
        REQUIRE(gfx::gl4::RenderSystem<gfx::gl4::GL4Traits>::create().has_value());
#endif
#if (MORPHEUS_RENDER_SYSTEM_DIRECT_X12)
        STATIC_REQUIRE_FALSE(ExposesRenderSystem<Visualisation<gfx::d3d12::RenderSystem>>);
        STATIC_REQUIRE_FALSE(ExposesWindow<Visualisation<gfx::d3d12::RenderSystem>>);
        {
            gfx::WindowConfig d3dConfig;
            d3dConfig.windowName = "Visualisation D3D12 Window";
            d3dConfig.width = 240u;
            d3dConfig.height = 160u;
            d3dConfig.visible = false;
            d3dConfig.fullScreen = false;

            auto d3dVis = Visualisation<gfx::d3d12::RenderSystem>::create(d3dConfig);
            REQUIRE(d3dVis.has_value());
        }
#endif
    }
}

TEST_CASE("Test headless Tui initialisation, move semantics, and escape cancellation", "[morpheus.vis.tui]")
{
    SECTION("Default backend renders header, footer, and tab 1 and cancels on Escape")
    {
        VisualisationConfig initial;
        initial.selectedApi = API::Vulkan;
        initial.windowConfig.colourDepth = 24;

        Tui tui(initial);
        Tui movedCtor(std::move(tui));
        Tui movedAssign(VisualisationConfig{});
        movedAssign = std::move(movedCtor);

        REQUIRE(movedAssign.activeTab() == 0);
        REQUIRE_FALSE(movedAssign.isFinished());
        REQUIRE_FALSE(movedAssign.result().has_value());

        auto const frame = movedAssign.render();
        REQUIRE(frame.find("MORPHEUS") != std::string::npos);
        REQUIRE(frame.find("1. Select Target Graphics Render System") != std::string::npos);
        REQUIRE(frame.find("Cancel") != std::string::npos);

        REQUIRE(movedAssign.sendKey(TuiKey::Escape));
        REQUIRE(movedAssign.isFinished());
        REQUIRE_FALSE(movedAssign.result().has_value());
    }

    SECTION("Unavailable initial API falls back to index 0 and 16-bit depth initialises cleanly")
    {
        VisualisationConfig initial;
        initial.selectedApi = API::D3D12;
        initial.windowConfig.colourDepth = 16;

        Tui tui(initial);
        REQUIRE(tui.activeTab() == 0);
        REQUIRE_FALSE(tui.render().empty());
    }

    SECTION("Empty render systems list exercises fallback adapter query")
    {
        TuiBackend emptyBackend;
        emptyBackend.queryRenderSystems = [] { return std::vector<RenderSystemInfo>{}; };

        Tui tui(VisualisationConfig{}, std::move(emptyBackend));
        REQUIRE_FALSE(tui.isFinished());
        REQUIRE_FALSE(tui.result().has_value());
    }
}

TEST_CASE("Test headless Tui navigation bar and all API render settings tabs", "[morpheus.vis.tui]")
{
    VisualisationConfig initial;
    initial.selectedApi = API::Vulkan;

    SECTION("Navigate tabs via tab menu Tab/ShiftTab and nav bar Next, Previous, and Cancel buttons")
    {
        Tui tui(initial, makeAllApisBackend(false));
        REQUIRE(tui.activeTab() == 0);

        // Tab/ShiftTab cycle within the horizontal tab menu
        tui.sendKey(TuiKey::Tab);
        REQUIRE(tui.activeTab() == 1);
        tui.sendKey(TuiKey::ShiftTab);
        REQUIRE(tui.activeTab() == 0);

        // Move focus down: tabMenu -> tab0 radiobox (4 entries: 0, 1, 2, 3) -> navBar (< Previous)
        for (int i = 0; i < 5; ++i)
        {
            tui.sendKey(TuiKey::ArrowDown);
        }

        // Focus Next > and press Return
        tui.sendKey(TuiKey::ArrowRight);
        tui.sendKey(TuiKey::Return);
        REQUIRE(tui.activeTab() == 1);

        // Focus < Previous and press Return
        tui.sendKey(TuiKey::ArrowLeft);
        tui.sendKey(TuiKey::Return);
        REQUIRE(tui.activeTab() == 0);

        // Focus Cancel / Exit (index 3 in navBar) and press Return
        tui.sendKey(TuiKey::ArrowRight); // Next >
        tui.sendKey(TuiKey::ArrowRight); // Launch Window
        tui.sendKey(TuiKey::ArrowRight); // Cancel / Exit
        tui.sendKey(TuiKey::Return);
        REQUIRE(tui.isFinished());
        REQUIRE_FALSE(tui.result().has_value());
    }

    SECTION("Switching render system in Tab 1 updates Tab 3 API-specific settings across all APIs")
    {
        Tui tui(initial, makeAllApisBackend(false));

        // 0: Vulkan
        tui.sendKey(TuiKey::ArrowRight); // tab 1
        tui.sendKey(TuiKey::ArrowRight); // tab 2 (Render Settings)
        REQUIRE(tui.activeTab() == 2);
        auto const vulkanFrame = tui.render();
        REQUIRE(vulkanFrame.find("VK_LAYER_KHRONOS_validation") != std::string::npos);

        // Toggle validation checkbox on Tab 3 and return focus to tabMenu
        tui.sendKey(TuiKey::ArrowDown);
        tui.sendKey(TuiKey::Space);
        tui.sendKey(TuiKey::ArrowUp);

        // Go back to Tab 0 and switch to OpenGL4 (index 1)
        tui.sendKey(TuiKey::ArrowLeft);
        tui.sendKey(TuiKey::ArrowLeft);
        REQUIRE(tui.activeTab() == 0);
        tui.sendKey(TuiKey::ArrowDown); // focus radiobox item 0
        tui.sendKey(TuiKey::ArrowDown); // item 1: OpenGL 4
        tui.sendKey(TuiKey::Space);     // select OpenGL 4
        REQUIRE(tui.render().find("OpenGL 4") != std::string::npos);

        tui.sendKey(TuiKey::ArrowUp);    // item 0
        tui.sendKey(TuiKey::ArrowUp);    // back to tabMenu
        tui.sendKey(TuiKey::ArrowRight); // tab 1
        tui.sendKey(TuiKey::ArrowRight); // tab 2
        REQUIRE(tui.render().find("OpenGL Core Profile") != std::string::npos);

        // Switch to Metal (index 2)
        tui.sendKey(TuiKey::ArrowLeft);
        tui.sendKey(TuiKey::ArrowLeft);
        tui.sendKey(TuiKey::ArrowDown); // radiobox item 0
        tui.sendKey(TuiKey::ArrowDown); // item 1
        tui.sendKey(TuiKey::ArrowDown); // item 2: Metal
        tui.sendKey(TuiKey::Space);
        REQUIRE(tui.render().find("Metal") != std::string::npos);

        tui.sendKey(TuiKey::ArrowUp);
        tui.sendKey(TuiKey::ArrowUp);
        tui.sendKey(TuiKey::ArrowUp); // back to tabMenu
        tui.sendKey(TuiKey::ArrowRight);
        tui.sendKey(TuiKey::ArrowRight);
        REQUIRE(tui.render().find("Metal validation") != std::string::npos);

        // Switch to D3D12 (index 3)
        tui.sendKey(TuiKey::ArrowLeft);
        tui.sendKey(TuiKey::ArrowLeft);
        tui.sendKey(TuiKey::ArrowDown); // radiobox item 0
        tui.sendKey(TuiKey::ArrowDown); // item 1
        tui.sendKey(TuiKey::ArrowDown); // item 2
        tui.sendKey(TuiKey::ArrowDown); // item 3: Direct3D 12
        tui.sendKey(TuiKey::Space);
        REQUIRE(tui.render().find("Direct3D 12") != std::string::npos);

        tui.sendKey(TuiKey::ArrowUp);
        tui.sendKey(TuiKey::ArrowUp);
        tui.sendKey(TuiKey::ArrowUp);
        tui.sendKey(TuiKey::ArrowUp); // back to tabMenu
        tui.sendKey(TuiKey::ArrowRight);
        tui.sendKey(TuiKey::ArrowRight);
        REQUIRE(tui.render().find("DXIL") != std::string::npos);
    }
}

TEST_CASE("Test headless Tui Tab 2 adapters and video modes", "[morpheus.vis.tui]")
{
    VisualisationConfig initial;
    initial.selectedApi = API::Vulkan;

    Tui tui(initial, makeAllApisBackend(true));

    // Switch to Tab 2 (Adapters & Modes)
    tui.sendKey(TuiKey::ArrowRight);
    REQUIRE(tui.activeTab() == 1);
    auto const initialTab2 = tui.render();
    REQUIRE(initialTab2.find("Display 1 (2560x1440, primary)") != std::string::npos);
    REQUIRE(initialTab2.find("Primary Mock GPU") != std::string::npos);
    REQUIRE(initialTab2.find("1920 x 1080") != std::string::npos);

    // ArrowDown through monitorRadiobox (2 items: 0, 1) and adapterRadiobox (2 items: 0, 1) into modeRadiobox (item 0)
    tui.sendKey(TuiKey::ArrowDown); // monitor 0
    tui.sendKey(TuiKey::ArrowDown); // monitor 1
    tui.sendKey(TuiKey::ArrowDown); // adapter 0
    tui.sendKey(TuiKey::ArrowDown); // adapter 1
    tui.sendKey(TuiKey::ArrowDown); // mode 0

    // Select mode 1 (1280x720 @ 120 Hz, 24 bpp)
    tui.sendKey(TuiKey::ArrowDown);
    tui.sendKey(TuiKey::Space);
    REQUIRE_FALSE(tui.render().empty());

    // Select mode 2 (800x600 @ 144 Hz, 16 bpp)
    tui.sendKey(TuiKey::ArrowDown);
    tui.sendKey(TuiKey::Space);
    REQUIRE_FALSE(tui.render().empty());

    // ArrowDown to Apply Video Mode button and click it
    tui.sendKey(TuiKey::ArrowDown);
    tui.sendKey(TuiKey::Return);

    // ArrowDown to navBar (< Previous), ArrowRight x2 -> Launch Window
    tui.sendKey(TuiKey::ArrowDown);
    tui.sendKey(TuiKey::ArrowRight);
    tui.sendKey(TuiKey::ArrowRight);
    tui.sendKey(TuiKey::Return);

    REQUIRE(tui.isFinished());
    auto const res = tui.result();
    REQUIRE(res.has_value());
    REQUIRE(res->windowConfig.width == 800);
    REQUIRE(res->windowConfig.height == 600);
    REQUIRE(res->windowConfig.colourDepth == 16);
    REQUIRE(res->windowConfig.monitor == gfx::Monitor{"Display 1", 0, 0, 2560, 1440, true});
    REQUIRE(res->targetFps == 144);

    SECTION("Switching monitor refreshes video modes and sets target monitor in result")
    {
        Tui tuiMonitor(initial, makeAllApisBackend(true));
        tuiMonitor.sendKey(TuiKey::ArrowRight); // Tab 2
        REQUIRE(tuiMonitor.render().find("1920 x 1080") != std::string::npos);

        // Select Display 2 (index 1 in monitorRadiobox)
        tuiMonitor.sendKey(TuiKey::ArrowDown); // monitor 0
        tuiMonitor.sendKey(TuiKey::ArrowDown); // monitor 1: Display 2
        tuiMonitor.sendKey(TuiKey::Space);

        auto const frame = tuiMonitor.render();
        REQUIRE(frame.find("1280 x 720") != std::string::npos);
        REQUIRE(frame.find("1920 x 1080") == std::string::npos);

        // Move down to navBar: adapter (2) + mode (2) + apply (1) + navBar (1)
        for (int i = 0; i < 6; ++i)
        {
            tuiMonitor.sendKey(TuiKey::ArrowDown);
        }
        tuiMonitor.sendKey(TuiKey::ArrowRight); // Next >
        tuiMonitor.sendKey(TuiKey::ArrowRight); // Launch Window
        tuiMonitor.sendKey(TuiKey::Return);

        auto const monitorRes = tuiMonitor.result();
        REQUIRE(monitorRes.has_value());
        REQUIRE(monitorRes->windowConfig.monitor == gfx::Monitor{"Display 2", -1280, 0, 1280, 720, false});
        REQUIRE(monitorRes->windowConfig.width == 1280);
        REQUIRE(monitorRes->windowConfig.height == 720);
    }

    SECTION("Switching to an adapter with no video modes falls back cleanly")
    {
        Tui tui2(initial, makeAllApisBackend(true));
        tui2.sendKey(TuiKey::ArrowRight); // Tab 2
        REQUIRE_FALSE(tui2.render().empty());

        tui2.sendKey(TuiKey::ArrowDown); // monitorRadiobox item 0
        tui2.sendKey(TuiKey::ArrowDown); // monitorRadiobox item 1
        tui2.sendKey(TuiKey::ArrowDown); // adapterRadiobox item 0
        tui2.sendKey(TuiKey::ArrowDown); // item 1: Secondary Mock GPU
        tui2.sendKey(TuiKey::Space);
        auto const frame = tui2.render();
        REQUIRE(frame.find("Secondary Mock GPU") != std::string::npos);
        REQUIRE(frame.find("1920 x 1080 @ 60 Hz (32 bpp)") != std::string::npos);
    }
}

TEST_CASE("Test headless Tui Tab 4 visualisation parameters", "[morpheus.vis.tui]")
{
    VisualisationConfig initial;
    initial.selectedApi = API::Vulkan;

    Tui tui(initial, makeAllApisBackend(true));

    // Switch to Tab 4 (index 3)
    tui.sendKey(TuiKey::ArrowRight);
    tui.sendKey(TuiKey::ArrowRight);
    tui.sendKey(TuiKey::ArrowRight);
    REQUIRE(tui.activeTab() == 3);
    REQUIRE(tui.render().find("4. Visualisation Parameters") != std::string::npos);

    // MSAA (4 items: 0..3): enter at 0, move to index 2 (4x MSAA), select
    tui.sendKey(TuiKey::ArrowDown); // msaa 0
    tui.sendKey(TuiKey::ArrowDown); // msaa 1
    tui.sendKey(TuiKey::ArrowDown); // msaa 2
    tui.sendKey(TuiKey::Space);
    tui.sendKey(TuiKey::ArrowDown); // msaa 3

    // FPS (5 items: 0..4, starts focused at selectedFps = 1): move to index 2 (120 FPS), select
    tui.sendKey(TuiKey::ArrowDown); // enter fpsRadiobox at focused index 1 (60 FPS)
    tui.sendKey(TuiKey::ArrowDown); // fps 2 (120 FPS)
    tui.sendKey(TuiKey::Space);
    tui.sendKey(TuiKey::ArrowDown); // fps 3
    tui.sendKey(TuiKey::ArrowDown); // fps 4

    // Theme (4 items: 0..3): enter at 0, move to index 1 (Midnight Black), select
    tui.sendKey(TuiKey::ArrowDown); // theme 0
    tui.sendKey(TuiKey::ArrowDown); // theme 1
    tui.sendKey(TuiKey::Space);
    tui.sendKey(TuiKey::ArrowDown); // theme 2
    tui.sendKey(TuiKey::ArrowDown); // theme 3

    // Launch via navBar
    tui.sendKey(TuiKey::ArrowDown); // navBar < Previous
    tui.sendKey(TuiKey::ArrowRight);
    tui.sendKey(TuiKey::ArrowRight);
    tui.sendKey(TuiKey::Return);

    auto const res = tui.result();
    REQUIRE(res.has_value());
    REQUIRE(res->msaaSamples == 4);
    REQUIRE(res->targetFps == 120);
    REQUIRE(res->theme.find("Midnight Black") != std::string::npos);
}

TEST_CASE("Test headless Tui Tab 5 window configuration, parsing fallbacks, and buttons", "[morpheus.vis.tui]")
{
    VisualisationConfig initial;
    initial.selectedApi = API::Vulkan;
    initial.windowConfig.windowName = "App";
    initial.windowConfig.width = 800;
    initial.windowConfig.height = 600;
    initial.windowConfig.startX = 10;
    initial.windowConfig.startY = 20;

    SECTION("Edit window fields, toggle options, and confirm via Tab 5 Launch Window button")
    {
        Tui tui(initial, makeAllApisBackend(true));

        // Navigate to Tab 5 (index 4)
        for (int i = 0; i < 4; ++i)
        {
            tui.sendKey(TuiKey::ArrowRight);
        }
        REQUIRE(tui.activeTab() == 4);
        REQUIRE(tui.render().find("5. Window Setup & Configuration Summary") != std::string::npos);

        // Title input
        tui.sendKey(TuiKey::ArrowDown);
        clearAndType(tui, initial.windowConfig.windowName.size(), "MyViewer");

        // Width input
        tui.sendKey(TuiKey::Tab);
        clearAndType(tui, 4, "1600");

        // Height input
        tui.sendKey(TuiKey::Tab);
        clearAndType(tui, 4, "900");

        // Start X input
        tui.sendKey(TuiKey::Tab);
        clearAndType(tui, 4, "120");

        // Start Y input
        tui.sendKey(TuiKey::Tab);
        clearAndType(tui, 4, "240");

        // Colour depth radiobox (3 items: 0, 1, 2) -> select index 1 (24-bit)
        tui.sendKey(TuiKey::Tab);       // depth 0
        tui.sendKey(TuiKey::ArrowDown); // depth 1
        tui.sendKey(TuiKey::Space);
        tui.sendKey(TuiKey::ArrowDown); // depth 2

        // Fullscreen checkbox -> toggle to true
        tui.sendKey(TuiKey::ArrowDown);
        tui.sendKey(TuiKey::Space);

        // Visible checkbox -> toggle to false
        tui.sendKey(TuiKey::ArrowDown);
        tui.sendKey(TuiKey::Space);

        // Launch Window button (first button in Tab 5 button row)
        tui.sendKey(TuiKey::ArrowDown);
        tui.sendKey(TuiKey::Return);

        REQUIRE(tui.isFinished());
        auto const res = tui.result();
        REQUIRE(res.has_value());
        REQUIRE(res->windowConfig.windowName == "MyViewer");
        REQUIRE(res->windowConfig.width == 1600);
        REQUIRE(res->windowConfig.height == 900);
        REQUIRE(res->windowConfig.startX == 120);
        REQUIRE(res->windowConfig.startY == 240);
        REQUIRE(res->windowConfig.colourDepth == 24);
        REQUIRE(res->windowConfig.fullScreen);
        REQUIRE_FALSE(res->windowConfig.visible);
    }

    SECTION("Invalid and out-of-range numeric inputs fall back to initial configuration values")
    {
        Tui tui(initial, makeAllApisBackend(true));

        for (int i = 0; i < 4; ++i)
        {
            tui.sendKey(TuiKey::ArrowRight);
        }

        // Skip Title
        tui.sendKey(TuiKey::ArrowDown);

        // Width: non-numeric string -> catch(...) fallback
        tui.sendKey(TuiKey::Tab);
        clearAndType(tui, 4, "abc");

        // Height: 0 -> out-of-range fallback
        tui.sendKey(TuiKey::Tab);
        clearAndType(tui, 4, "0");

        // Start X: > 65535 -> out-of-range fallback
        tui.sendKey(TuiKey::Tab);
        clearAndType(tui, 4, "70000");

        // Skip Start Y, Depth (3 items), Fullscreen, Visible -> Launch Window
        tui.sendKey(TuiKey::Tab);       // Start Y
        tui.sendKey(TuiKey::Tab);       // Depth 0
        tui.sendKey(TuiKey::ArrowDown); // Depth 1
        tui.sendKey(TuiKey::ArrowDown); // Depth 2
        tui.sendKey(TuiKey::ArrowDown); // Fullscreen
        tui.sendKey(TuiKey::ArrowDown); // Visible
        tui.sendKey(TuiKey::ArrowDown); // Launch Window
        tui.sendKey(TuiKey::Return);

        auto const res = tui.result();
        REQUIRE(res.has_value());
        REQUIRE(res->windowConfig.width == initial.windowConfig.width);
        REQUIRE(res->windowConfig.height == initial.windowConfig.height);
        REQUIRE(res->windowConfig.startX == initial.windowConfig.startX);
        REQUIRE(res->windowConfig.startY == initial.windowConfig.startY);
    }

    SECTION("Tab 5 Return to Settings resets active tab and Exit without Launching cancels")
    {
        auto navigateToTab5Buttons = [](Tui& t)
        {
            for (int i = 0; i < 4; ++i)
            {
                t.sendKey(TuiKey::ArrowRight);
            }
            t.sendKey(TuiKey::ArrowDown); // Title
            for (int i = 0; i < 5; ++i)
            {
                t.sendKey(TuiKey::Tab); // Width, Height, StartX, StartY, Depth 0
            }
            for (int i = 0; i < 5; ++i)
            {
                t.sendKey(TuiKey::ArrowDown); // Depth 1, Depth 2, Fullscreen, Visible, Launch Window
            }
        };

        Tui tui(initial, makeAllApisBackend(true));
        navigateToTab5Buttons(tui);
        REQUIRE(tui.activeTab() == 4);

        // Move to Return to Settings and click
        tui.sendKey(TuiKey::ArrowRight);
        tui.sendKey(TuiKey::Return);
        REQUIRE(tui.activeTab() == 0);
        REQUIRE_FALSE(tui.isFinished());

        // Return to Tab 5 and click Exit without Launching
        Tui tui2(initial, makeAllApisBackend(true));
        navigateToTab5Buttons(tui2);
        tui2.sendKey(TuiKey::ArrowRight); // Return to Settings
        tui2.sendKey(TuiKey::ArrowRight); // Exit without Launching
        tui2.sendKey(TuiKey::Return);

        REQUIRE(tui2.isFinished());
        REQUIRE_FALSE(tui2.result().has_value());
    }
}

TEST_CASE("Test TUI adapter string conversion and detail formatting helpers", "[morpheus.vis.tui]")
{
    struct FullMockAdapter
    {
        std::uint32_t deviceId = 0x1234u;
        std::string deviceName;
        gfx::Vendor deviceVendor = gfx::Vendor::NVidia;
        bool lowPower = false;
        bool removable = false;
        bool discrete = false;
        bool integrated = false;
        std::uint64_t memoryBytes = 0;
        std::uint32_t vulkanApiVersion = 0;
        std::vector<gfx::VideoMode> modes;

        [[nodiscard]] auto id() const noexcept -> std::uint32_t { return deviceId; }
        [[nodiscard]] auto name() const noexcept -> std::string_view { return deviceName; }
        [[nodiscard]] auto vendor() const noexcept -> gfx::Vendor { return deviceVendor; }
        [[nodiscard]] auto isLowPower() const noexcept -> bool { return lowPower; }
        [[nodiscard]] auto isRemovable() const noexcept -> bool { return removable; }
        [[nodiscard]] auto isDiscrete() const noexcept -> bool { return discrete; }
        [[nodiscard]] auto isIntegrated() const noexcept -> bool { return integrated; }
        [[nodiscard]] auto memory() const noexcept -> std::uint64_t { return memoryBytes; }
        [[nodiscard]] auto apiVersion() const noexcept -> std::uint32_t { return vulkanApiVersion; }
        [[nodiscard]] auto getVideoModes(gfx::Monitor const&) const -> std::vector<gfx::VideoMode> const& { return modes; }
    };

    struct WideStringMockAdapter
    {
        std::string deviceId;
        std::wstring deviceName;
        gfx::Vendor deviceVendor = gfx::Vendor::Intel;
        std::vector<gfx::VideoMode> modes;

        [[nodiscard]] auto id() const noexcept -> std::string const& { return deviceId; }
        [[nodiscard]] auto name() const noexcept -> std::wstring_view { return deviceName; }
        [[nodiscard]] auto vendor() const noexcept -> gfx::Vendor { return deviceVendor; }
        [[nodiscard]] auto getVideoModes(gfx::Monitor const&) const -> std::vector<gfx::VideoMode> const& { return modes; }
    };

    STATIC_REQUIRE(gfx::concepts::Adapter<FullMockAdapter>);
    STATIC_REQUIRE(gfx::concepts::Adapter<WideStringMockAdapter>);

    SECTION("toUtf8String converts narrow and wide strings with non-ASCII fallback")
    {
        REQUIRE(detail::toUtf8String(std::string_view{"NVIDIA RTX"}) == "NVIDIA RTX");
        std::wstring wide = L"GPU-";
        wide.push_back(static_cast<wchar_t>(0x00E9));
        REQUIRE(detail::toUtf8String(std::wstring_view{wide}) == "GPU-?");
    }

    SECTION("formatAdapterDetails and toHardwareAdapterInfo cover discrete, low-power, removable, memory, and API version")
    {
        FullMockAdapter const discreteAdapter{
            0x2684u,
            "Discrete Test GPU",
            gfx::Vendor::NVidia,
            true,
            true,
            true,
            false,
            8ULL * 1024 * 1024 * 1024,
            (1u << 22u) | (3u << 12u) | 250u,
            {gfx::VideoMode{1920, 1080, 32, 60}},
        };
        REQUIRE(discreteAdapter.vendor() == gfx::Vendor::NVidia);

        gfx::Monitor const testMonitor{"Display 1", 0, 0, 1920, 1080, true};
        auto const info = detail::toHardwareAdapterInfo(discreteAdapter, testMonitor);
        REQUIRE(info.name == "Discrete Test GPU");
        REQUIRE(info.details.find("Device ID: 0x2684") != std::string::npos);
        REQUIRE(info.details.find("Low-Power GPU") != std::string::npos);
        REQUIRE(info.details.find("External eGPU") != std::string::npos);
        REQUIRE(info.details.find("Discrete GPU") != std::string::npos);
        REQUIRE(info.details.find("Memory: 8.0 GB") != std::string::npos);
        REQUIRE(info.details.find("API 1.3.250") != std::string::npos);
        REQUIRE(info.videoModes.size() == 1u);
        REQUIRE(info.videoModes.front() == gfx::VideoMode{1920, 1080, 32, 60});
    }

    SECTION("formatAdapterDetails covers integrated GPU with zero memory and API version")
    {
        FullMockAdapter const integratedAdapter{
            0x0100u,
            "Integrated Test GPU",
            gfx::Vendor::Intel,
            false,
            false,
            false,
            true,
            0u,
            0u,
            {},
        };

        auto const details = detail::formatAdapterDetails(integratedAdapter);
        REQUIRE(details.find("Device ID: 0x100") != std::string::npos);
        REQUIRE(details.find("Integrated GPU") != std::string::npos);
        REQUIRE(details.find("Low-Power") == std::string::npos);
        REQUIRE(details.find("External eGPU") == std::string::npos);
        REQUIRE(details.find("Memory:") == std::string::npos);
        REQUIRE(details.find("API ") == std::string::npos);
    }

    SECTION("toHardwareAdapterInfo handles non-integral IDs and wide adapter names")
    {
        WideStringMockAdapter const wideAdapter{
            "pci-0000:01:00.0",
            L"Wide GPU",
            gfx::Vendor::Intel,
            {gfx::VideoMode{1280, 720, 32, 120}},
        };
        REQUIRE(wideAdapter.vendor() == gfx::Vendor::Intel);

        gfx::Monitor const testMonitor{"Display 1", 0, 0, 1280, 720, true};
        auto const info = detail::toHardwareAdapterInfo(wideAdapter, testMonitor);
        REQUIRE(info.name == "Wide GPU");
        REQUIRE(info.details == "Device ID: pci-0000:01:00.0");
        REQUIRE(info.videoModes.size() == 1u);
    }
}

} // namespace morpheus::vis
