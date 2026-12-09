#include <morpheus/gfx/d3d12/detail/render_window.hpp>
#include <morpheus/gfx/d3d12/render_system.hpp>
#include <morpheus/gfx/d3d12/render_window.hpp>

#include <catch2/catch_all.hpp>

#include <cstdint>
#include <string>
#include <utility>

namespace morpheus::gfx::d3d12::test
{

namespace
{

[[nodiscard]] auto hiddenWindowConfig(std::string title = "D3D12 Test Window", std::uint16_t const width = 320u, std::uint16_t const height = 240u)
    -> RenderWindow::Config
{
    RenderWindow::Config config;
    config.windowName = std::move(title);
    config.width = width;
    config.height = height;
    config.colourDepth = 32u;
    config.visible = false;
    config.fullScreen = false;
    return config;
}

} // namespace

TEST_CASE("D3D12 swap chain descriptor builder maps WindowConfig and SwapChainOptions", "[morpheus.gfx.d3d12.render_window.swap_chain_desc]")
{
    SECTION("Back buffer format selection maps colour depth and explicit overrides")
    {
        STATIC_REQUIRE(detail::selectBackBufferFormat(32u) == DXGI_FORMAT_R8G8B8A8_UNORM);
        STATIC_REQUIRE(detail::selectBackBufferFormat(24u) == DXGI_FORMAT_R8G8B8A8_UNORM);
        STATIC_REQUIRE(detail::selectBackBufferFormat(16u) == DXGI_FORMAT_R8G8B8A8_UNORM);
        STATIC_REQUIRE(detail::selectBackBufferFormat(0u) == DXGI_FORMAT_R8G8B8A8_UNORM);
        STATIC_REQUIRE(detail::selectBackBufferFormat(30u) == DXGI_FORMAT_R10G10B10A2_UNORM);
        STATIC_REQUIRE(detail::selectBackBufferFormat(64u) == DXGI_FORMAT_R16G16B16A16_FLOAT);
        STATIC_REQUIRE(detail::selectBackBufferFormat(32u, DXGI_FORMAT_B8G8R8A8_UNORM) == DXGI_FORMAT_B8G8R8A8_UNORM);

        STATIC_REQUIRE(detail::isSupportedFlipModelFormat(DXGI_FORMAT_R8G8B8A8_UNORM));
        STATIC_REQUIRE(detail::isSupportedFlipModelFormat(DXGI_FORMAT_B8G8R8A8_UNORM));
        STATIC_REQUIRE(detail::isSupportedFlipModelFormat(DXGI_FORMAT_R10G10B10A2_UNORM));
        STATIC_REQUIRE(detail::isSupportedFlipModelFormat(DXGI_FORMAT_R16G16B16A16_FLOAT));
        STATIC_REQUIRE_FALSE(detail::isSupportedFlipModelFormat(DXGI_FORMAT_UNKNOWN));
        STATIC_REQUIRE_FALSE(detail::isSupportedFlipModelFormat(DXGI_FORMAT_B5G6R5_UNORM));
        STATIC_REQUIRE_FALSE(detail::isSupportedFlipModelFormat(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB));

        STATIC_REQUIRE(detail::isSupportedFlipSwapEffect(DXGI_SWAP_EFFECT_FLIP_DISCARD));
        STATIC_REQUIRE(detail::isSupportedFlipSwapEffect(DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL));
        STATIC_REQUIRE_FALSE(detail::isSupportedFlipSwapEffect(DXGI_SWAP_EFFECT_DISCARD));
        STATIC_REQUIRE_FALSE(detail::isSupportedFlipSwapEffect(DXGI_SWAP_EFFECT_SEQUENTIAL));
    }

    SECTION("Default WindowConfig builds a double-buffered flip-discard swap chain descriptor")
    {
        gfx::WindowConfig const config;
        detail::SwapChainOptions const options;

        auto const descWithTearing = detail::buildSwapChainDesc(800u, 600u, config, options, true);
        REQUIRE(descWithTearing.has_value());
        REQUIRE(descWithTearing->Width == 800u);
        REQUIRE(descWithTearing->Height == 600u);
        REQUIRE(descWithTearing->Format == DXGI_FORMAT_R8G8B8A8_UNORM);
        REQUIRE(descWithTearing->Stereo == FALSE);
        REQUIRE(descWithTearing->SampleDesc.Count == 1u);
        REQUIRE(descWithTearing->SampleDesc.Quality == 0u);
        REQUIRE(descWithTearing->BufferUsage == DXGI_USAGE_RENDER_TARGET_OUTPUT);
        REQUIRE(descWithTearing->BufferCount == 2u);
        REQUIRE(descWithTearing->Scaling == DXGI_SCALING_STRETCH);
        REQUIRE(descWithTearing->SwapEffect == DXGI_SWAP_EFFECT_FLIP_DISCARD);
        REQUIRE(descWithTearing->AlphaMode == DXGI_ALPHA_MODE_UNSPECIFIED);
        REQUIRE(descWithTearing->Flags == static_cast<UINT>(DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING));

        auto const descWithoutTearing = detail::buildSwapChainDesc(800u, 600u, config, options, false);
        REQUIRE(descWithoutTearing.has_value());
        REQUIRE(descWithoutTearing->Flags == 0u);
    }

    SECTION("Zero dimensions are clamped to 1x1 and custom options are respected")
    {
        gfx::WindowConfig config;
        config.colourDepth = 30u;

        detail::SwapChainOptions options;
        options.bufferCount = 3u;
        options.format = DXGI_FORMAT_B8G8R8A8_UNORM;
        options.scaling = DXGI_SCALING_NONE;
        options.swapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        options.alphaMode = DXGI_ALPHA_MODE_IGNORE;
        options.allowTearing = false;

        auto const desc = detail::buildSwapChainDesc(0u, 0u, config, options, true);
        REQUIRE(desc.has_value());
        REQUIRE(desc->Width == 1u);
        REQUIRE(desc->Height == 1u);
        REQUIRE(desc->BufferCount == 3u);
        REQUIRE(desc->Format == DXGI_FORMAT_B8G8R8A8_UNORM);
        REQUIRE(desc->Scaling == DXGI_SCALING_NONE);
        REQUIRE(desc->SwapEffect == DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL);
        REQUIRE(desc->AlphaMode == DXGI_ALPHA_MODE_IGNORE);
        REQUIRE(desc->Flags == 0u);
    }

    SECTION("Invalid buffer count, swap effect, or format are rejected")
    {
        gfx::WindowConfig const config;

        detail::SwapChainOptions tooFewBuffers;
        tooFewBuffers.bufferCount = 1u;
        REQUIRE_FALSE(detail::buildSwapChainDesc(320u, 240u, config, tooFewBuffers, false).has_value());

        detail::SwapChainOptions tooManyBuffers;
        tooManyBuffers.bufferCount = detail::kMaxSwapChainBufferCount + 1u;
        REQUIRE_FALSE(detail::buildSwapChainDesc(320u, 240u, config, tooManyBuffers, false).has_value());

        detail::SwapChainOptions nonFlipEffect;
        nonFlipEffect.swapEffect = DXGI_SWAP_EFFECT_DISCARD;
        REQUIRE_FALSE(detail::buildSwapChainDesc(320u, 240u, config, nonFlipEffect, false).has_value());

        detail::SwapChainOptions badFormat;
        badFormat.format = DXGI_FORMAT_B5G6R5_UNORM;
        REQUIRE_FALSE(detail::buildSwapChainDesc(320u, 240u, config, badFormat, false).has_value());
    }

    SECTION("Present parameters enforce DXGI_PRESENT_ALLOW_TEARING preconditions")
    {
        STATIC_REQUIRE(detail::calculatePresentParameters(true, true, false) == detail::PresentParameters{1u, 0u});
        STATIC_REQUIRE(detail::calculatePresentParameters(true, true, true) == detail::PresentParameters{1u, 0u});
        STATIC_REQUIRE(detail::calculatePresentParameters(false, true, false) == detail::PresentParameters{0u, DXGI_PRESENT_ALLOW_TEARING});
        STATIC_REQUIRE(detail::calculatePresentParameters(false, true, true) == detail::PresentParameters{0u, 0u});
        STATIC_REQUIRE(detail::calculatePresentParameters(false, false, false) == detail::PresentParameters{0u, 0u});
    }
}

TEST_CASE("D3D12 RenderWindow validates creation inputs", "[morpheus.gfx.d3d12.render_window.validation]")
{
    auto renderSystemResult = RenderSystem::create();
    INFO("RenderSystem::create() error: " << (renderSystemResult ? std::string{} : renderSystemResult.error()));
    REQUIRE(renderSystemResult.has_value());
    RenderSystem const renderSystem(std::move(renderSystemResult).value());

    auto const config = hiddenWindowConfig("D3D12 Validation Window");

    REQUIRE_FALSE(RenderWindow::create(nullptr, renderSystem.device(), renderSystem.commandQueue(), config).has_value());
    REQUIRE_FALSE(RenderWindow::create(renderSystem.factory(), nullptr, renderSystem.commandQueue(), config).has_value());
    REQUIRE_FALSE(RenderWindow::create(renderSystem.factory(), renderSystem.device(), nullptr, config).has_value());
    REQUIRE_FALSE(RenderWindow::create(nullptr, renderSystem.device(), renderSystem.commandQueue(), static_cast<HWND>(nullptr), config).has_value());

    // Null and invalid external window handles fail cleanly
    REQUIRE_FALSE(renderSystem.createWindow(static_cast<RenderWindow::WindowHandle>(nullptr), config).has_value());
    auto const invalidHandle = reinterpret_cast<HWND>(static_cast<std::uintptr_t>(0xDEADBEEFu));
    REQUIRE_FALSE(renderSystem.createWindow(invalidHandle, config).has_value());

    // Invalid swap chain options fail cleanly
    RenderWindow::SwapChainOptions invalidOptions;
    invalidOptions.bufferCount = 1u;
    auto invalidSwapChainResult = renderSystem.createWindow(config, invalidOptions);
    REQUIRE_FALSE(invalidSwapChainResult.has_value());
    REQUIRE_FALSE(invalidSwapChainResult.error().empty());

    // Missing monitor fails cleanly
    RenderWindow::Config badMonitorConfig = config;
    badMonitorConfig.monitor = Monitor{"MissingD3D12Display", 0, 0, 0, 0, false};
    auto badMonitorResult = renderSystem.createWindow(badMonitorConfig);
    REQUIRE_FALSE(badMonitorResult.has_value());
    REQUIRE_FALSE(badMonitorResult.error().empty());
}

TEST_CASE("D3D12 RenderWindow lifecycle, presentation, resize, and move semantics", "[morpheus.gfx.d3d12.render_window.lifecycle]")
{
    auto renderSystemResult = RenderSystem::create();
    INFO("RenderSystem::create() error: " << (renderSystemResult ? std::string{} : renderSystemResult.error()));
    REQUIRE(renderSystemResult.has_value());
    RenderSystem const renderSystem(std::move(renderSystemResult).value());

    auto const config = hiddenWindowConfig("D3D12 Lifecycle Window", 320u, 200u);
    auto windowResult = renderSystem.createWindow(config);
    INFO("RenderSystem::createWindow() error: " << (windowResult ? std::string{} : windowResult.error()));
    REQUIRE(windowResult.has_value());

    RenderWindow window(std::move(windowResult).value());
    HWND const originalHandle = window.getHandle();
    REQUIRE(originalHandle != nullptr);
    REQUIRE(::IsWindow(originalHandle) != 0);
    REQUIRE(window.getInstance() != nullptr);
    REQUIRE(window.name() == "D3D12 Lifecycle Window");
    REQUIRE(window.width() == 320u);
    REQUIRE(window.height() == 200u);
    REQUIRE(window.colourDepth() == 32u);
    (void)window.startX();
    (void)window.startY();
    (void)window.refreshRate();
    (void)window.monitor();
    (void)window.hasFocus();
    REQUIRE_FALSE(window.fullScreen());
    REQUIRE_FALSE(window.visible());
    REQUIRE(window.backingScaleFactor() >= 1.0);
    REQUIRE(window.drawableWidth() == 320u);
    REQUIRE(window.drawableHeight() == 200u);

    // Swap chain state and back buffers
    REQUIRE(window.swapChain() != nullptr);
    REQUIRE(window.commandQueue() == renderSystem.commandQueue());
    REQUIRE(window.bufferCount() == 2u);
    REQUIRE(window.format() == DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(window.swapChainWidth() == 320u);
    REQUIRE(window.swapChainHeight() == 200u);
    REQUIRE(window.vsync());
    REQUIRE(window.currentBackBufferIndex() < window.bufferCount());
    REQUIRE(window.currentBackBuffer() != nullptr);
    REQUIRE(window.backBuffer(window.bufferCount()) == nullptr);

    for (std::uint32_t i = 0u; i < window.bufferCount(); ++i)
    {
        ID3D12Resource* const buffer = window.backBuffer(i);
        REQUIRE(buffer != nullptr);
        D3D12_RESOURCE_DESC const resDesc = buffer->GetDesc();
        REQUIRE(resDesc.Width == 320u);
        REQUIRE(resDesc.Height == 200u);
        REQUIRE(resDesc.Format == DXGI_FORMAT_R8G8B8A8_UNORM);
    }

    // Present with VSync enabled and disabled, then drain GPU queue
    auto presentResult = window.present();
    INFO("present() with vsync error: " << (presentResult ? std::string{} : presentResult.error()));
    REQUIRE(presentResult.has_value());

    window.setVSync(false);
    REQUIRE_FALSE(window.vsync());
    auto presentNoVsyncResult = window.present();
    INFO("present() without vsync error: " << (presentNoVsyncResult ? std::string{} : presentNoVsyncResult.error()));
    REQUIRE(presentNoVsyncResult.has_value());

    window.setVSync(true);
    REQUIRE(window.vsync());
    REQUIRE(window.waitForGpu().has_value());

    // Explicit swap chain resize validates zero sizes and updates back buffer dimensions
    REQUIRE_FALSE(window.resizeSwapChain(0u, 200u).has_value());
    REQUIRE_FALSE(window.resizeSwapChain(320u, 0u).has_value());
    REQUIRE(window.resizeSwapChain(320u, 200u).has_value()); // no-op same size

    auto resizeResult = window.resizeSwapChain(480u, 270u);
    INFO("resizeSwapChain() error: " << (resizeResult ? std::string{} : resizeResult.error()));
    REQUIRE(resizeResult.has_value());
    REQUIRE(window.swapChainWidth() == 480u);
    REQUIRE(window.swapChainHeight() == 270u);
    REQUIRE(window.currentBackBuffer() != nullptr);
    REQUIRE(window.currentBackBuffer()->GetDesc().Width == 480u);
    REQUIRE(window.currentBackBuffer()->GetDesc().Height == 270u);

    // Move construction transfers ownership and leaves moved-from window in a safe empty state
    RenderWindow moved(std::move(window));
    REQUIRE(moved.getHandle() == originalHandle);
    REQUIRE(moved.swapChain() != nullptr);
    REQUIRE(moved.commandQueue() == renderSystem.commandQueue());
    REQUIRE(moved.bufferCount() == 2u);
    REQUIRE(moved.swapChainWidth() == 480u);
    REQUIRE(moved.swapChainHeight() == 270u);

    REQUIRE(window.getHandle() == nullptr);
    REQUIRE(window.swapChain() == nullptr);
    REQUIRE(window.commandQueue() == nullptr);
    REQUIRE(window.bufferCount() == 0u);
    REQUIRE(window.format() == DXGI_FORMAT_UNKNOWN);
    REQUIRE(window.swapChainWidth() == 0u);
    REQUIRE(window.swapChainHeight() == 0u);
    REQUIRE(window.drawableWidth() == 0u);
    REQUIRE(window.drawableHeight() == 0u);
    REQUIRE_FALSE(window.visible());
    REQUIRE_FALSE(window.hasFocus());
    REQUIRE(window.currentBackBufferIndex() == 0u);
    REQUIRE(window.currentBackBuffer() == nullptr);
    REQUIRE(window.backBuffer(0u) == nullptr);
    REQUIRE_FALSE(window.present().has_value());
    REQUIRE_FALSE(window.resizeSwapChain(100u, 100u).has_value());
    REQUIRE(window.waitForGpu().has_value());
    window.resize();
    window.show();
    window.run();

    // Self-move-assignment preserves state
    auto& selfRef = moved;
    moved = std::move(selfRef);
    REQUIRE(moved.getHandle() == originalHandle);
    REQUIRE(moved.swapChain() != nullptr);

    // Move-assignment onto a live window releases the previous swap chain and window cleanly
    RenderWindow::SwapChainOptions tripleBufferOptions;
    tripleBufferOptions.bufferCount = 3u;
    tripleBufferOptions.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    tripleBufferOptions.swapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    tripleBufferOptions.vsync = false;

    auto secondResult = renderSystem.createWindow(hiddenWindowConfig("D3D12 Triple Buffer Window", 256u, 192u), tripleBufferOptions);
    INFO("Triple-buffer createWindow() error: " << (secondResult ? std::string{} : secondResult.error()));
    REQUIRE(secondResult.has_value());

    HWND const secondHandle = secondResult->getHandle();
    moved = std::move(secondResult).value();
    REQUIRE(moved.getHandle() == secondHandle);
    REQUIRE(::IsWindow(originalHandle) == 0);
    REQUIRE(moved.bufferCount() == 3u);
    REQUIRE(moved.format() == DXGI_FORMAT_B8G8R8A8_UNORM);
    REQUIRE_FALSE(moved.vsync());
    REQUIRE(moved.swapChainWidth() == 256u);
    REQUIRE(moved.swapChainHeight() == 192u);
    REQUIRE(moved.present().has_value());
}

TEST_CASE("D3D12 RenderWindow wraps an externally owned Win32 HWND without taking ownership", "[morpheus.gfx.d3d12.render_window.external]")
{
    auto renderSystemResult = RenderSystem::create();
    INFO("RenderSystem::create() error: " << (renderSystemResult ? std::string{} : renderSystemResult.error()));
    REQUIRE(renderSystemResult.has_value());
    RenderSystem const renderSystem(std::move(renderSystemResult).value());

    HINSTANCE const hInstance = ::GetModuleHandle(nullptr);
    constexpr char const* className = "MorpheusExternalD3D12TestClass";
    ::WNDCLASSA wc{};
    wc.lpfnWndProc = ::DefWindowProcA;
    wc.cbWndExtra = sizeof(LONG_PTR);
    wc.hInstance = hInstance;
    wc.lpszClassName = className;
    ::RegisterClassA(&wc);

    RECT desiredClient{0, 0, 240, 160};
    DWORD const style = WS_OVERLAPPEDWINDOW;
    REQUIRE(::AdjustWindowRect(&desiredClient, style, FALSE) != 0);

    HWND const externalHwnd = ::CreateWindowA(className,
                                              "External D3D12 Host Window",
                                              style,
                                              CW_USEDEFAULT,
                                              CW_USEDEFAULT,
                                              desiredClient.right - desiredClient.left,
                                              desiredClient.bottom - desiredClient.top,
                                              nullptr,
                                              nullptr,
                                              hInstance,
                                              nullptr);
    REQUIRE(externalHwnd != nullptr);
    REQUIRE(::IsWindow(externalHwnd) != 0);

    constexpr auto sentinel = static_cast<LONG_PTR>(0x13572468);
    ::SetWindowLongPtr(externalHwnd, 0, sentinel);
    REQUIRE(::GetWindowLongPtr(externalHwnd, 0) == sentinel);

    {
        auto wrappedResult = renderSystem.createWindow(externalHwnd);
        INFO("RenderSystem::createWindow(external) error: " << (wrappedResult ? std::string{} : wrappedResult.error()));
        REQUIRE(wrappedResult.has_value());

        RenderWindow wrapped(std::move(wrappedResult).value());
        REQUIRE(wrapped.getHandle() == externalHwnd);
        REQUIRE(::GetWindowLongPtr(externalHwnd, 0) == sentinel);
        REQUIRE(wrapped.name() == "External D3D12 Host Window");
        REQUIRE(wrapped.width() == 240u);
        REQUIRE(wrapped.height() == 160u);
        REQUIRE(wrapped.swapChain() != nullptr);
        REQUIRE(wrapped.swapChainWidth() == 240u);
        REQUIRE(wrapped.swapChainHeight() == 160u);
        REQUIRE(wrapped.present().has_value());

        // Resizing the host HWND updates both window dimensions and D3D12 swap chain back buffers
        RECT resizedClient{0, 0, 384, 216};
        REQUIRE(::AdjustWindowRect(&resizedClient, style, FALSE) != 0);
        REQUIRE(
            ::SetWindowPos(
                externalHwnd, nullptr, 0, 0, resizedClient.right - resizedClient.left, resizedClient.bottom - resizedClient.top, SWP_NOMOVE | SWP_NOZORDER) !=
            0);
        wrapped.resize();
        REQUIRE(wrapped.width() == 384u);
        REQUIRE(wrapped.height() == 216u);
        REQUIRE(wrapped.swapChainWidth() == 384u);
        REQUIRE(wrapped.swapChainHeight() == 216u);
        REQUIRE(wrapped.currentBackBuffer() != nullptr);
        REQUIRE(wrapped.currentBackBuffer()->GetDesc().Width == 384u);
        REQUIRE(wrapped.currentBackBuffer()->GetDesc().Height == 216u);
        REQUIRE(wrapped.present().has_value());

        // Move construction preserves external HWND without modifying caller's extra window data
        RenderWindow moved(std::move(wrapped));
        REQUIRE(moved.getHandle() == externalHwnd);
        REQUIRE(::GetWindowLongPtr(externalHwnd, 0) == sentinel);
        REQUIRE(wrapped.getHandle() == nullptr);
        REQUIRE(wrapped.swapChain() == nullptr);
    }

    // External HWND and caller metadata remain intact after D3D12 RenderWindow teardown
    REQUIRE(::IsWindow(externalHwnd) != 0);
    REQUIRE(::GetWindowLongPtr(externalHwnd, 0) == sentinel);

    // Re-attaching a fresh D3D12 swap chain to the same external HWND succeeds cleanly
    {
        auto rewrappedResult = renderSystem.createWindow(externalHwnd);
        INFO("Re-wrap RenderSystem::createWindow(external) error: " << (rewrappedResult ? std::string{} : rewrappedResult.error()));
        REQUIRE(rewrappedResult.has_value());
        REQUIRE(rewrappedResult->getHandle() == externalHwnd);
        REQUIRE(rewrappedResult->swapChain() != nullptr);
    }
    REQUIRE(::IsWindow(externalHwnd) != 0);

    ::DestroyWindow(externalHwnd);
    ::UnregisterClassA(className, hInstance);
}

} // namespace morpheus::gfx::d3d12::test
