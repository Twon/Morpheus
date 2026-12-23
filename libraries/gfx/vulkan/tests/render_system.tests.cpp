#include <morpheus/core/base/platform.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/gfx/platform/concepts/render_window.hpp>
#include <morpheus/gfx/platform/os.hpp>
#include <morpheus/gfx/platform/window_loop.hpp>
#include <morpheus/gfx/vulkan/render_system.hpp>

#include <catch2/catch_all.hpp>

#include <vulkan/vulkan.hpp>
#include <vulkan/vulkan_raii.hpp>

#include <concepts>
#include <cstdlib>
#include <iostream>
#include <type_traits>
#include <utility>
#include <vector>

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    #include <X11/Xlib.h>
#endif

namespace morpheus::gfx::vulkan
{

TEST_CASE("Verify the Graphics API and concepts", "[morpheus.gfx.vulkan.render_system.api]")
{
    STATIC_REQUIRE(gfx::concepts::RenderSystem<RenderSystem>);
    STATIC_REQUIRE(gfx::concepts::RenderWindow<RenderWindow>);
    STATIC_REQUIRE(gfx::concepts::RenderWindow<RenderSystem::Window>);
    STATIC_REQUIRE(gfx::concepts::RenderWindow<RenderSystem::RenderWindow>);
    STATIC_REQUIRE(std::same_as<RenderSystem::Window, RenderWindow>);
    STATIC_REQUIRE(std::same_as<RenderSystem::RenderWindow, RenderWindow>);
    STATIC_REQUIRE(RenderSystem::getGraphicsApi() == "Vulkan");
    STATIC_REQUIRE(!RenderSystem::getGraphicsApiDescription().empty());

    STATIC_REQUIRE_FALSE(std::copy_constructible<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_convertible_v<RenderWindow&&, RenderWindow>);
}

TEST_CASE("Resolve Vulkan adapter selection by UUID and vendor/device ID", "[morpheus.gfx.vulkan.render_system]")
{
    boost::uuids::uuid const uuidA{
        {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10}
    };
    boost::uuids::uuid const uuidB{
        {0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01}
    };

    Adapter const gpuA("GPU A", 0x1001u, Vendor::AmdAti, vk::PhysicalDeviceType::eIntegratedGpu, 0, uuidA, 0, 0);
    Adapter const gpuB("GPU B", 0x2002u, Vendor::NVidia, vk::PhysicalDeviceType::eDiscreteGpu, 0, uuidB, 0, 0);
    AdapterList const candidates{gpuA, gpuB};

    SECTION("Empty candidate list returns nullopt")
    {
        REQUIRE_FALSE(detail::findMatchingAdapterIndex({}, std::nullopt).has_value());
        REQUIRE_FALSE(detail::findMatchingAdapterIndex({}, gpuA).has_value());
    }

    SECTION("Unspecified requested adapter selects first candidate")
    {
        auto const idx = detail::findMatchingAdapterIndex(candidates, std::nullopt);
        REQUIRE(idx.has_value());
        REQUIRE(*idx == 0u);
    }

    SECTION("Non-nil UUID matches exact candidate")
    {
        Adapter const byUuid("Renamed", 0x9999u, Vendor::Unknown, vk::PhysicalDeviceType::eOther, 0, uuidB, 0, 0);
        auto const idx = detail::findMatchingAdapterIndex(candidates, byUuid);
        REQUIRE(idx.has_value());
        REQUIRE(*idx == 1u);
    }

    SECTION("Nil UUID falls back to matching vendor and device ID")
    {
        Adapter const byVendorId("Fallback", 0x2002u, Vendor::NVidia, vk::PhysicalDeviceType::eOther, 0, boost::uuids::uuid{}, 0, 0);
        auto const idx = detail::findMatchingAdapterIndex(candidates, byVendorId);
        REQUIRE(idx.has_value());
        REQUIRE(*idx == 1u);
    }

    SECTION("Unmatched UUID and vendor/device ID returns nullopt")
    {
        boost::uuids::uuid const uuidMissing{
            {0xFF, 0xFE, 0xFD, 0xFC, 0xFB, 0xFA, 0xF9, 0xF8, 0xF7, 0xF6, 0xF5, 0xF4, 0xF3, 0xF2, 0xF1, 0xF0}
        };
        Adapter const missing("Missing", 0xFFFFu, Vendor::Unknown, vk::PhysicalDeviceType::eOther, 0, uuidMissing, 0, 0);
        REQUIRE_FALSE(detail::findMatchingAdapterIndex(candidates, missing).has_value());
    }
}

TEST_CASE("Create Vulkan RenderSystem from pre-enumerated adapter", "[morpheus.gfx.vulkan.render_system]")
{
    auto const adapters = RenderSystem::enumerateAdapters();
    if (!adapters.empty())
    {
        // LCOV_EXCL_START
        // Headless CI runners do not have a Vulkan ICD installed.
        auto renderSystem = RenderSystem::create(adapters.front());
        REQUIRE(renderSystem.has_value());
        REQUIRE(renderSystem->selectedAdapter().has_value());
        REQUIRE(renderSystem->selectedAdapter()->name() == adapters.front().name());
        // LCOV_EXCL_STOP
    }

    boost::uuids::uuid const bogusUuid{
        {0xFF, 0xFE, 0xFD, 0xFC, 0xFB, 0xFA, 0xF9, 0xF8, 0xF7, 0xF6, 0xF5, 0xF4, 0xF3, 0xF2, 0xF1, 0xF0}
    };
    Adapter const missing("Missing GPU", 0xFFFFFFFFu, Vendor::Unknown, vk::PhysicalDeviceType::eOther, 0, bogusUuid, 0, 0);
    auto missingResult = RenderSystem::create(missing);
    REQUIRE_FALSE(missingResult.has_value());
    REQUIRE_FALSE(missingResult.error().empty());
}

TEST_CASE("Vulkan RenderSystem creates an encapsulated RenderWindow with an internal presentation surface", "[morpheus.gfx.vulkan.render_system.window]")
{
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    if (std::getenv("DISPLAY") == nullptr)
    {
        return; // LCOV_EXCL_LINE
    }
#endif

    RenderWindow::Config config;
    config.windowName = "Vulkan Platform Window";
    config.width = 320u;
    config.height = 200u;
    config.colourDepth = 32u;
    config.visible = false;
    config.fullScreen = false;

    auto const adapters = RenderSystem::enumerateAdapters();
    if (!adapters.empty())
    {
        auto renderSystem = RenderSystem::create(adapters.front());
        REQUIRE(renderSystem.has_value());

        auto windowResult = renderSystem->createWindow(config);
        REQUIRE(windowResult.has_value());

        RenderWindow window(std::move(windowResult).value());
        auto const originalHandle = window.getHandle();
        REQUIRE(originalHandle != RenderWindow::WindowHandle{});
        REQUIRE(window.name() == "Vulkan Platform Window");
        REQUIRE(window.width() == 320u);
        REQUIRE(window.height() == 200u);
        REQUIRE(window.colourDepth() == 32u);
        REQUIRE(window.startX() == config.startX);
        REQUIRE(window.startY() == config.startY);
        (void)window.refreshRate();
        (void)window.monitor();
        (void)window.hasFocus();
        REQUIRE_FALSE(window.fullScreen());
        REQUIRE_FALSE(window.visible());
        REQUIRE(window.backingScaleFactor() >= 1.0);
        REQUIRE(window.drawableWidth() >= window.width());
        REQUIRE(window.drawableHeight() >= window.height());

        window.resize();
        window.show();

        WindowLoop loop;
        bool updated = false;
        REQUIRE(loop.addWindow(window, [&] { updated = true; }));
        REQUIRE(loop.pollEvents());
        REQUIRE(updated);

        // Move construction, self-move, and move assignment preserve lifetime ordering (surface before window)
        RenderWindow moved{std::move(window)};
        REQUIRE(moved.getHandle() == originalHandle);
        REQUIRE(window.getHandle() == RenderWindow::WindowHandle{});

        auto& selfRef = moved;
        moved = std::move(selfRef);
        REQUIRE(moved.getHandle() == originalHandle);

        auto secondResult = renderSystem->createWindow(config);
        REQUIRE(secondResult.has_value());
        auto const secondHandle = secondResult->getHandle();
        moved = std::move(secondResult).value();
        REQUIRE(moved.getHandle() == secondHandle);

        moved.close();
        REQUIRE(moved.getHandle() == RenderWindow::WindowHandle{});
        moved.close();
        REQUIRE(moved.getHandle() == RenderWindow::WindowHandle{});

        // Closing an externally attached window preserves the borrowed native handle and surface
        auto hostWindowResult = gfx::os::RenderWindow::create(config);
        REQUIRE(hostWindowResult.has_value());
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
        XSync(hostWindowResult->getDisplay(), False);
#endif
        auto attachedWindowResult = renderSystem->attachWindow(hostWindowResult->getHandle(), config);
        REQUIRE(attachedWindowResult.has_value());
        attachedWindowResult->close();
        REQUIRE(attachedWindowResult->getHandle() == hostWindowResult->getHandle());

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
        moved.onNativeWindowDestroyed();
        REQUIRE(moved.getHandle() == RenderWindow::WindowHandle{});

        // External native destruction of an owned window clears both the Vulkan surface and window handle
        auto externalDestroyResult = renderSystem->createWindow(config);
        REQUIRE(externalDestroyResult.has_value());
        auto& externalDestroyWindow = externalDestroyResult.value();
        XDestroyWindow(externalDestroyWindow.getDisplay(), externalDestroyWindow.getHandle());
        XSync(externalDestroyWindow.getDisplay(), False);
        externalDestroyWindow.onNativeWindowDestroyed();
        REQUIRE(externalDestroyWindow.getHandle() == RenderWindow::WindowHandle{});
#endif

        // Missing monitor without explicit bounds fails cleanly across all platforms
        RenderWindow::Config badMonitorConfig = config;
        badMonitorConfig.monitor = Monitor{"MissingVulkanDisplay", 0, 0, 0, 0, false};
        auto badWindow = renderSystem->createWindow(badMonitorConfig);
        REQUIRE_FALSE(badWindow.has_value());
        REQUIRE_FALSE(badWindow.error().empty());

        // Null external window handle fails cleanly across all platforms
        auto nullExternalWindow = renderSystem->attachWindow(RenderWindow::WindowHandle{});
        REQUIRE_FALSE(nullExternalWindow.has_value());
        REQUIRE_FALSE(nullExternalWindow.error().empty());
    }
}

} // namespace morpheus::gfx::vulkan

/*
TEST_CASE("Create a vulkan render system", "[morpheus.gfx.vulkan.render_system]")
{
        uint32_t version = 0;
        VkResult res = vkEnumerateInstanceVersion(&version);
        INFO("The Vulkan version is " << VK_VERSION_MAJOR(version) <<"."<< VK_VERSION_MINOR(version) <<"."<< VK_VERSION_PATCH(version));

        uint32_t instance_layer_count = 0;
        res = vkEnumerateInstanceLayerProperties(&instance_layer_count, nullptr);

        INFO("Found " << instance_layer_count << " layers in Vulkan instance.");
        std::vector<VkLayerProperties> layers(instance_layer_count);
        res = vkEnumerateInstanceLayerProperties(&instance_layer_count, layers.data());

        std::vector<char const *> layer_names(instance_layer_count);
        std::transform(layers.begin(), layers.end(), layer_names.begin(), [](const auto& element) { return element.layerName;});
        std::for_each(layers.begin(), layers.end(),  [](const auto& element) { INFO("Layer: " << element.layerName);});

//    for (const auto& element : layers)
//    {
//        res = vkEnumerateInstanceExtensionProperties(layer_name, &instance_extension_count, NULL);
//
//    }
//    layer_props.instance_extensions.resize(instance_extension_count);
//    instance_extensions = layer_props.instance_extensions.data();
//    res = vkEnumerateInstanceExtensionProperties(layer_name, &instance_extension_count, instance_extensions);
    CHECK(true);
    char const* const appName = "My Vulkan Test Case";
    char const* const engineName = "My Vulkan Test Case Engine";
    vk::raii::Context context;
    vk::ApplicationInfo applicationInfo(appName, 1, engineName, 1, VK_API_VERSION_1_1);
    vk::InstanceCreateInfo instanceCreateInfo({}, &applicationInfo);
    vk::raii::Instance instance(context, instanceCreateInfo);
    auto const physicalDevices = instance.enumeratePhysicalDevices();
    WARN("The num physical devices is " << physicalDevices.size());
    for (auto const& device : physicalDevices)
    {
        auto const& props = device.getProperties();
        WARN("Devices apiVersion is " << props.apiVersion);
        WARN("Devices driverVersion is " << props.driverVersion);
        WARN("Devices vendorId is " << props.vendorID);
        CHECK(true);
        //    auto const displayProperties = device.getDisplayPropertiesKHR();
        //    INFO("The num physical devices displays is " << displayProperties.size());
    }
    //    std::vector<VkPhysicalDeviceProperties> devices_properties(gpu_count);
    //    res = vkEnumeratePhysicalDevices(instance, &gpu_count, devices.data());
    //    vkGetPhysicalDeviceProperties(devices[0], &devices_properties[0]);

    //    INFO("The result is " << res)
    //    CHECK(!res);
    //    CHECK(gpu_count > 0);
}
*/
