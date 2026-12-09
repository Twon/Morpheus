#include <morpheus/core/base/debugging.hpp>
#include <morpheus/core/conformance/format.hpp>
#include <morpheus/core/conformance/outptr.hpp>
#include <morpheus/gfx/d3d12/render_window.hpp>
#include <morpheus/gfx/platform/win32/error.hpp>

#include <d3d12.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morpheus::gfx::d3d12
{

namespace
{

[[nodiscard]] auto formatHResultError(std::string_view const context, HRESULT const hr) -> std::string
{
    return conf::fmt::format("{}: HRESULT 0x{:08X} ({})", context, static_cast<std::uint32_t>(hr), gfx::win32::GetLastErrorString(static_cast<DWORD>(hr)));
}

[[nodiscard]] auto validateCreationInputs(IDXGIFactory4 const* const factory, ID3D12Device const* const device, ID3D12CommandQueue const* const commandQueue)
    -> conf::exp::expected<void, std::string>
{
    if (factory == nullptr)
    {
        return conf::exp::unexpected(std::string{"Cannot create D3D12 render window: DXGI factory is null."});
    }
    if (device == nullptr)
    {
        return conf::exp::unexpected(std::string{"Cannot create D3D12 render window: D3D12 device is null."});
    }
    if (commandQueue == nullptr)
    {
        return conf::exp::unexpected(std::string{"Cannot create D3D12 render window: D3D12 command queue is null."});
    }
    return {};
}

[[nodiscard]] auto queryTearingSupport(IDXGIFactory4* const factory) noexcept -> bool
{
    DXGIFactory5 factory5;
    if (FAILED(factory->QueryInterface(__uuidof(IDXGIFactory5), conf::ptr::out_ptr(factory5))) || !factory5)
    {
        return false;
    }

    BOOL allowTearing = FALSE;
    if (FAILED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allowTearing, sizeof(allowTearing))))
    {
        return false;
    }
    return allowTearing == TRUE;
}

[[nodiscard]] auto acquireBackBuffers(IDXGISwapChain3* const swapChain, std::uint32_t const bufferCount)
    -> conf::exp::expected<std::vector<D3D12Resource>, std::string>
{
    std::vector<D3D12Resource> buffers;
    buffers.reserve(bufferCount);
    for (UINT index = 0u; index < static_cast<UINT>(bufferCount); ++index)
    {
        D3D12Resource buffer;
        HRESULT const hr = swapChain->GetBuffer(index, __uuidof(ID3D12Resource), conf::ptr::out_ptr(buffer));
        if (FAILED(hr))
        {
            return conf::exp::unexpected(formatHResultError("Failed to acquire DXGI swap chain back buffer", hr));
        }
        buffers.push_back(std::move(buffer));
    }
    return buffers;
}

} // namespace

RenderWindow::RenderWindow(gfx::win32::RenderWindow&& window,
                           D3D12CommandQueue&& commandQueue,
                           wil::unique_handle&& fenceEvent,
                           D3D12Fence&& fence,
                           DXGISwapChain&& swapChain,
                           std::vector<D3D12Resource>&& backBuffers,
                           std::uint32_t const swapChainWidth,
                           std::uint32_t const swapChainHeight,
                           std::uint32_t const bufferCount,
                           DXGI_FORMAT const format,
                           UINT const swapChainFlags,
                           bool const vsync,
                           bool const allowTearing) noexcept
    : mWindow(std::move(window))
    , mCommandQueue(std::move(commandQueue))
    , mFenceEvent(std::move(fenceEvent))
    , mFence(std::move(fence))
    , mSwapChain(std::move(swapChain))
    , mBackBuffers(std::move(backBuffers))
    , mFenceValue(0u)
    , mSwapChainWidth(swapChainWidth)
    , mSwapChainHeight(swapChainHeight)
    , mBufferCount(bufferCount)
    , mFormat(format)
    , mSwapChainFlags(swapChainFlags)
    , mVSync(vsync)
    , mAllowTearing(allowTearing)
{}

RenderWindow::RenderWindow(RenderWindow&& rhs) noexcept
    : mWindow(std::move(rhs.mWindow))
    , mCommandQueue(std::move(rhs.mCommandQueue))
    , mFenceEvent(std::move(rhs.mFenceEvent))
    , mFence(std::move(rhs.mFence))
    , mSwapChain(std::move(rhs.mSwapChain))
    , mBackBuffers(std::move(rhs.mBackBuffers))
    , mFenceValue(std::exchange(rhs.mFenceValue, 0u))
    , mSwapChainWidth(std::exchange(rhs.mSwapChainWidth, 0u))
    , mSwapChainHeight(std::exchange(rhs.mSwapChainHeight, 0u))
    , mBufferCount(std::exchange(rhs.mBufferCount, 0u))
    , mFormat(std::exchange(rhs.mFormat, DXGI_FORMAT_UNKNOWN))
    , mSwapChainFlags(std::exchange(rhs.mSwapChainFlags, 0u))
    , mVSync(std::exchange(rhs.mVSync, false))
    , mAllowTearing(std::exchange(rhs.mAllowTearing, false))
{}

auto RenderWindow::operator=(RenderWindow&& rhs) noexcept -> RenderWindow&
{
    if (this != &rhs)
    {
        // Drain GPU work and release the DXGI swap chain while the existing Win32 HWND is still alive.
        releaseResources();

        mWindow = std::move(rhs.mWindow);
        mCommandQueue = std::move(rhs.mCommandQueue);
        mFenceEvent = std::move(rhs.mFenceEvent);
        mFence = std::move(rhs.mFence);
        mSwapChain = std::move(rhs.mSwapChain);
        mBackBuffers = std::move(rhs.mBackBuffers);
        mFenceValue = std::exchange(rhs.mFenceValue, 0u);
        mSwapChainWidth = std::exchange(rhs.mSwapChainWidth, 0u);
        mSwapChainHeight = std::exchange(rhs.mSwapChainHeight, 0u);
        mBufferCount = std::exchange(rhs.mBufferCount, 0u);
        mFormat = std::exchange(rhs.mFormat, DXGI_FORMAT_UNKNOWN);
        mSwapChainFlags = std::exchange(rhs.mSwapChainFlags, 0u);
        mVSync = std::exchange(rhs.mVSync, false);
        mAllowTearing = std::exchange(rhs.mAllowTearing, false);
    }
    return *this;
}

RenderWindow::~RenderWindow() noexcept
{
    releaseResources();
}

void RenderWindow::waitForGpuNoexcept() noexcept
{
    if (!mCommandQueue || !mFence || !mFenceEvent)
    {
        return;
    }

    ++mFenceValue;
    std::uint64_t const targetValue = mFenceValue;
    if (FAILED(mCommandQueue->Signal(mFence.get(), targetValue)))
    {
        return;
    }

    if (mFence->GetCompletedValue() < targetValue)
    {
        if (SUCCEEDED(mFence->SetEventOnCompletion(targetValue, mFenceEvent.get())))
        {
            ::WaitForSingleObject(mFenceEvent.get(), INFINITE);
        }
    }
}

void RenderWindow::releaseResources() noexcept
{
    waitForGpuNoexcept();

    if (mSwapChain)
    {
        BOOL isFullscreen = FALSE;
        if (SUCCEEDED(mSwapChain->GetFullscreenState(&isFullscreen, nullptr)) && isFullscreen == TRUE)
        {
            (void)mSwapChain->SetFullscreenState(FALSE, nullptr);
        }
    }

    mBackBuffers.clear();
    mSwapChain.reset();
    mFence.reset();
    mFenceEvent.reset();
    mCommandQueue.reset();

    mFenceValue = 0u;
    mSwapChainWidth = 0u;
    mSwapChainHeight = 0u;
    mBufferCount = 0u;
    mFormat = DXGI_FORMAT_UNKNOWN;
    mSwapChainFlags = 0u;
    mVSync = false;
    mAllowTearing = false;
}

auto RenderWindow::attachSwapChain(IDXGIFactory4* const factory,
                                   ID3D12Device* const device,
                                   ID3D12CommandQueue* const commandQueue,
                                   gfx::win32::RenderWindow&& window,
                                   Config const& config,
                                   SwapChainOptions const& swapChainOptions) -> Expected
{
    bool const canTear = queryTearingSupport(factory);
    auto descResult = detail::buildSwapChainDesc(window.drawableWidth(), window.drawableHeight(), config, swapChainOptions, canTear);
    if (!descResult)
    {
        return conf::exp::unexpected(std::move(descResult).error());
    }
    DXGI_SWAP_CHAIN_DESC1 const desc = descResult.value();

    DXGISwapChain1 swapChain1;
    HRESULT hr = factory->CreateSwapChainForHwnd(commandQueue, window.getHandle(), &desc, nullptr, nullptr, conf::ptr::out_ptr(swapChain1));
    if (FAILED(hr))
    {
        return conf::exp::unexpected(formatHResultError("Failed to create DXGI swap chain for Win32 window", hr));
    }

    // Prevent DXGI from intercepting Alt+Enter and switching to exclusive fullscreen unexpectedly.
    (void)factory->MakeWindowAssociation(window.getHandle(), DXGI_MWA_NO_ALT_ENTER);

    DXGISwapChain swapChain;
    hr = swapChain1->QueryInterface(__uuidof(IDXGISwapChain3), conf::ptr::out_ptr(swapChain));
    if (FAILED(hr))
    {
        return conf::exp::unexpected(formatHResultError("Failed to query IDXGISwapChain3 interface", hr));
    }

    D3D12Fence fence;
    hr = device->CreateFence(0u, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), conf::ptr::out_ptr(fence));
    if (FAILED(hr))
    {
        return conf::exp::unexpected(formatHResultError("Failed to create D3D12 presentation fence", hr));
    }

    wil::unique_handle fenceEvent{::CreateEventW(nullptr, FALSE, FALSE, nullptr)};
    if (!fenceEvent)
    {
        return conf::exp::unexpected(conf::fmt::format("Failed to create Win32 fence event: {}", gfx::win32::GetLastErrorString(::GetLastError())));
    }

    auto buffersResult = acquireBackBuffers(swapChain.get(), desc.BufferCount);
    if (!buffersResult)
    {
        return conf::exp::unexpected(std::move(buffersResult).error());
    }

    commandQueue->AddRef();
    D3D12CommandQueue ownedQueue{commandQueue};
    bool const allowTearing = (desc.Flags & static_cast<UINT>(DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING)) != 0u;

    return Expected(RenderWindow(std::move(window),
                                 std::move(ownedQueue),
                                 std::move(fenceEvent),
                                 std::move(fence),
                                 std::move(swapChain),
                                 std::move(buffersResult).value(),
                                 static_cast<std::uint32_t>(desc.Width),
                                 static_cast<std::uint32_t>(desc.Height),
                                 static_cast<std::uint32_t>(desc.BufferCount),
                                 desc.Format,
                                 desc.Flags,
                                 swapChainOptions.vsync,
                                 allowTearing));
}

auto RenderWindow::create(IDXGIFactory4* const factory,
                          ID3D12Device* const device,
                          ID3D12CommandQueue* const commandQueue,
                          Config const& config,
                          SwapChainOptions const& swapChainOptions) -> Expected
{
    if (auto valid = validateCreationInputs(factory, device, commandQueue); !valid)
    {
        return conf::exp::unexpected(std::move(valid).error());
    }

    auto windowResult = gfx::win32::RenderWindow::create(config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    return attachSwapChain(factory, device, commandQueue, std::move(windowResult).value(), config, swapChainOptions);
}

auto RenderWindow::create(IDXGIFactory4* const factory,
                          ID3D12Device* const device,
                          ID3D12CommandQueue* const commandQueue,
                          WindowHandle const handle,
                          Config const& config,
                          SwapChainOptions const& swapChainOptions) -> Expected
{
    if (auto valid = validateCreationInputs(factory, device, commandQueue); !valid)
    {
        return conf::exp::unexpected(std::move(valid).error());
    }

    auto windowResult = gfx::win32::RenderWindow::create(handle, config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    return attachSwapChain(factory, device, commandQueue, std::move(windowResult).value(), config, swapChainOptions);
}

auto RenderWindow::resize() -> void
{
    mWindow.resize();

    WindowHandle const hWnd = mWindow.getHandle();
    if (!mSwapChain || hWnd == nullptr || ::IsIconic(hWnd) != FALSE)
    {
        return;
    }

    std::uint32_t const newWidth = mWindow.drawableWidth();
    std::uint32_t const newHeight = mWindow.drawableHeight();
    if (newWidth == 0u || newHeight == 0u)
    {
        return;
    }

    if (auto result = resizeSwapChain(newWidth, newHeight); !result)
    {
        debugPrint(conf::fmt::format("D3D12 RenderWindow::resize() failed: {}\n", result.error()));
    }
}

// LCOV_EXCL_START
auto RenderWindow::run() -> void
{
    if (mWindow.getHandle() == nullptr)
    {
        return;
    }
    mWindow.run();
}
// LCOV_EXCL_STOP

auto RenderWindow::present() -> conf::exp::expected<void, std::string>
{
    if (!mSwapChain)
    {
        return conf::exp::unexpected(std::string{"Cannot present on a moved-from or uninitialized D3D12 render window."});
    }

    BOOL isFullscreen = FALSE;
    (void)mSwapChain->GetFullscreenState(&isFullscreen, nullptr);

    auto const params = detail::calculatePresentParameters(mVSync, mAllowTearing, isFullscreen == TRUE);
    HRESULT const hr = mSwapChain->Present(params.syncInterval, params.flags);
    if (FAILED(hr))
    {
        return conf::exp::unexpected(formatHResultError("Failed to present DXGI swap chain", hr));
    }

    return {};
}

auto RenderWindow::resizeSwapChain(std::uint32_t const newWidth, std::uint32_t const newHeight) -> conf::exp::expected<void, std::string>
{
    if (!mSwapChain)
    {
        return conf::exp::unexpected(std::string{"Cannot resize swap chain on a moved-from or uninitialized D3D12 render window."});
    }
    if (newWidth == 0u || newHeight == 0u)
    {
        return conf::exp::unexpected(std::string{"Cannot resize D3D12 swap chain to zero width or height."});
    }
    if (newWidth == mSwapChainWidth && newHeight == mSwapChainHeight)
    {
        return {};
    }

    if (auto waitResult = waitForGpu(); !waitResult)
    {
        return conf::exp::unexpected(std::move(waitResult).error());
    }

    mBackBuffers.clear();

    HRESULT const hr =
        mSwapChain->ResizeBuffers(static_cast<UINT>(mBufferCount), static_cast<UINT>(newWidth), static_cast<UINT>(newHeight), mFormat, mSwapChainFlags);
    if (FAILED(hr))
    {
        return conf::exp::unexpected(formatHResultError("Failed to resize DXGI swap chain buffers", hr));
    }

    auto buffersResult = acquireBackBuffers(mSwapChain.get(), mBufferCount);
    if (!buffersResult)
    {
        return conf::exp::unexpected(std::move(buffersResult).error());
    }

    mBackBuffers = std::move(buffersResult).value();
    mSwapChainWidth = newWidth;
    mSwapChainHeight = newHeight;
    return {};
}

auto RenderWindow::waitForGpu() -> conf::exp::expected<void, std::string>
{
    if (!mCommandQueue || !mFence || !mFenceEvent)
    {
        return {};
    }

    ++mFenceValue;
    std::uint64_t const targetValue = mFenceValue;
    HRESULT hr = mCommandQueue->Signal(mFence.get(), targetValue);
    if (FAILED(hr))
    {
        return conf::exp::unexpected(formatHResultError("Failed to signal D3D12 command queue fence", hr));
    }

    if (mFence->GetCompletedValue() < targetValue)
    {
        hr = mFence->SetEventOnCompletion(targetValue, mFenceEvent.get());
        if (FAILED(hr))
        {
            return conf::exp::unexpected(formatHResultError("Failed to associate Win32 event with D3D12 fence", hr));
        }

        DWORD const waitResult = ::WaitForSingleObject(mFenceEvent.get(), INFINITE);
        if (waitResult != WAIT_OBJECT_0)
        {
            return conf::exp::unexpected(
                conf::fmt::format("Failed while waiting for D3D12 GPU fence event: {}", gfx::win32::GetLastErrorString(::GetLastError())));
        }
    }

    return {};
}

auto RenderWindow::currentBackBufferIndex() const noexcept -> std::uint32_t
{
    return mSwapChain ? static_cast<std::uint32_t>(mSwapChain->GetCurrentBackBufferIndex()) : 0u;
}

auto RenderWindow::backBuffer(std::uint32_t const index) const noexcept -> ID3D12Resource*
{
    if (index >= mBackBuffers.size())
    {
        return nullptr;
    }
    return mBackBuffers[index].get();
}

auto RenderWindow::currentBackBuffer() const noexcept -> ID3D12Resource*
{
    if (!mSwapChain)
    {
        return nullptr;
    }
    return backBuffer(currentBackBufferIndex());
}

} // namespace morpheus::gfx::d3d12
