#include <morpheus/core/base/debugging.hpp>
#include <morpheus/core/conformance/format.hpp>
#include <morpheus/core/conformance/outptr.hpp>
#include <morpheus/core/functional/function_ref.hpp>
#include <morpheus/gfx/d3d12/render_window.hpp>
#include <morpheus/gfx/platform/win32/error.hpp>

#include <d3d12.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morpheus::gfx::d3d12
{

namespace
{

/// Sentinel value returned by ID3D12Fence::GetCompletedValue() when the D3D12 device has been removed.
constexpr std::uint64_t kDeviceRemovedFenceValue = std::numeric_limits<std::uint64_t>::max();

/// Formats a failed HRESULT together with its system error description for diagnostics.
/// \param[in] context
///     Short description of the DirectX 12 / DXGI operation that failed.
/// \param[in] hr
///     The failing HRESULT error code.
/// \return A human-readable error message containing the hex HRESULT and Win32 error string.
[[nodiscard]] auto formatHResultError(std::string_view const context, HRESULT const hr) -> std::string
{
    return conf::fmt::format("{}: HRESULT 0x{:08X} ({})", context, static_cast<std::uint32_t>(hr), gfx::win32::GetLastErrorString(static_cast<DWORD>(hr)));
}

/// Formats a device-removal error by querying the owning ID3D12Device's removal reason from \p fence when available.
/// \param[in] fence
///     The fence that reported the UINT64_MAX device-removal sentinel.
/// \return A human-readable error message describing the device removal.
[[nodiscard]] auto formatDeviceRemovedError(ID3D12Fence* const fence) -> std::string
{
    if (fence != nullptr)
    {
        D3D12Device device;
        if (SUCCEEDED(fence->GetDevice(__uuidof(ID3D12Device), conf::ptr::out_ptr(device))) && device)
        {
            return formatHResultError("D3D12 device was removed while waiting for GPU fence", device->GetDeviceRemovedReason());
        }
    }
    return std::string{"D3D12 device was removed while waiting for GPU fence."};
}

/// Queries the current client-area pixel dimensions of a Win32 window handle.
/// \param[in] hWnd
///     Win32 window handle to inspect.
/// \return A `{width, height}` pair in pixels, or `{0, 0}` if \p hWnd is null or GetClientRect fails.
[[nodiscard]] auto queryClientSize(HWND const hWnd) noexcept -> std::pair<std::uint32_t, std::uint32_t>
{
    RECT clientRect{};
    if (hWnd == nullptr || ::GetClientRect(hWnd, &clientRect) == FALSE)
    {
        return {0u, 0u};
    }

    LONG const clientWidth = std::max<LONG>(clientRect.right - clientRect.left, 0);
    LONG const clientHeight = std::max<LONG>(clientRect.bottom - clientRect.top, 0);
    return {static_cast<std::uint32_t>(clientWidth), static_cast<std::uint32_t>(clientHeight)};
}

/// Validates that the required DXGI and DirectX 12 interfaces are non-null before creating a render window.
/// \param[in] factory
///     DXGI factory pointer to validate.
/// \param[in] device
///     DirectX 12 device pointer to validate.
/// \param[in] commandQueue
///     DirectX 12 direct command queue pointer to validate.
/// \return An empty expected on success, or an error describing the first null interface.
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

/// Queries whether the DXGI factory supports variable refresh rate / tearing presentation.
/// \param[in] factory
///     Active DXGI factory to query for IDXGIFactory5 tearing feature support.
/// \return True if DXGI_FEATURE_PRESENT_ALLOW_TEARING is supported; false otherwise.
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

/// Acquires all back buffer ID3D12Resource references from a DXGI swap chain.
/// \param[in] swapChain
///     Active swap chain whose back buffers are to be retrieved.
/// \param[in] bufferCount
///     Number of back buffers configured on \p swapChain.
/// \return An expected containing the acquired back buffer resources in index order, or an error message on failure.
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
{
    if (mWindow.getHandle() != nullptr)
    {
        mWindow.setResizeCallback(gfx::win32::RenderWindow::ResizeCallback{conf::fr::nontype<&RenderWindow::syncSwapChainToWindow>, *this});
    }
}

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
{
    rhs.mWindow.setResizeCallback(std::nullopt);
    if (mWindow.getHandle() != nullptr)
    {
        mWindow.setResizeCallback(gfx::win32::RenderWindow::ResizeCallback{conf::fr::nontype<&RenderWindow::syncSwapChainToWindow>, *this});
    }
}

auto RenderWindow::operator=(RenderWindow&& rhs) noexcept -> RenderWindow&
{
    if (this != &rhs)
    {
        // Detach resize callback, drain GPU work, and release the DXGI swap chain while the existing Win32 HWND is still alive.
        mWindow.setResizeCallback(std::nullopt);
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

        rhs.mWindow.setResizeCallback(std::nullopt);
        if (mWindow.getHandle() != nullptr)
        {
            mWindow.setResizeCallback(gfx::win32::RenderWindow::ResizeCallback{conf::fr::nontype<&RenderWindow::syncSwapChainToWindow>, *this});
        }
    }
    return *this;
}

RenderWindow::~RenderWindow() noexcept
{
    mWindow.setResizeCallback(std::nullopt);
    releaseResources();
}

auto RenderWindow::close() noexcept -> void
{
    bool const isExternallyAttached = !mWindow.ownsHandle() && mWindow.getHandle() != WindowHandle{};
    if (isExternallyAttached)
    {
        return;
    }

    mWindow.setResizeCallback(std::nullopt);
    releaseResources();
    mWindow.close();
}

void RenderWindow::syncSwapChainToWindow() noexcept
{
    WindowHandle const hWnd = mWindow.getHandle();
    if (!mSwapChain || hWnd == nullptr || ::IsIconic(hWnd) != FALSE)
    {
        return;
    }

    auto const [newWidth, newHeight] = queryClientSize(hWnd);
    if (newWidth == 0u || newHeight == 0u)
    {
        return;
    }

    try
    {
        if (auto result = resizeSwapChain(newWidth, newHeight); !result)
        {
            debugPrint(conf::fmt::format("D3D12 RenderWindow::resize() failed: {}\n", result.error()));
        }
    }
    catch (...)
    {
        // Avoid propagating formatting/allocation exceptions across Win32 WndProc boundaries.
    }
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

    std::uint64_t completed = mFence->GetCompletedValue();
    if (completed == kDeviceRemovedFenceValue || completed >= targetValue)
    {
        return;
    }

    if (SUCCEEDED(mFence->SetEventOnCompletion(targetValue, mFenceEvent.get())))
    {
        ::WaitForSingleObject(mFenceEvent.get(), INFINITE);
        return;
    }

    // Event registration failed (e.g. E_OUTOFMEMORY) while GPU work may still be pending;
    // poll fence completion until the queue finishes or the device is removed so back buffers remain alive.
    while (completed < targetValue && completed != kDeviceRemovedFenceValue)
    {
        ::SwitchToThread();
        completed = mFence->GetCompletedValue();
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
    auto const [clientWidth, clientHeight] = queryClientSize(window.getHandle());
    auto descResult = detail::buildSwapChainDesc(clientWidth, clientHeight, config, swapChainOptions, canTear);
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

auto RenderWindow::attach(IDXGIFactory4* const factory,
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

    auto windowResult = gfx::win32::RenderWindow::attach(handle, config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    return attachSwapChain(factory, device, commandQueue, std::move(windowResult).value(), config, swapChainOptions);
}

auto RenderWindow::resize() -> void
{
    mWindow.resize();
    syncSwapChainToWindow();
}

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

    bool const hasBackBuffers = (mBackBuffers.size() == mBufferCount);
    if (newWidth == mSwapChainWidth && newHeight == mSwapChainHeight)
    {
        if (hasBackBuffers)
        {
            return {};
        }

        auto buffersResult = acquireBackBuffers(mSwapChain.get(), mBufferCount);
        if (!buffersResult)
        {
            return conf::exp::unexpected(std::move(buffersResult).error());
        }
        mBackBuffers = std::move(buffersResult).value();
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
        if (auto restored = acquireBackBuffers(mSwapChain.get(), mBufferCount); restored)
        {
            mBackBuffers = std::move(restored).value();
        }
        return conf::exp::unexpected(formatHResultError("Failed to resize DXGI swap chain buffers", hr));
    }

    // DXGI has committed the new dimensions; record them before reacquiring buffers so a
    // subsequent same-size retry can complete buffer acquisition if allocation fails.
    mSwapChainWidth = newWidth;
    mSwapChainHeight = newHeight;

    auto buffersResult = acquireBackBuffers(mSwapChain.get(), mBufferCount);
    if (!buffersResult)
    {
        return conf::exp::unexpected(std::move(buffersResult).error());
    }

    mBackBuffers = std::move(buffersResult).value();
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

    std::uint64_t const completedBeforeWait = mFence->GetCompletedValue();
    if (completedBeforeWait == kDeviceRemovedFenceValue)
    {
        return conf::exp::unexpected(formatDeviceRemovedError(mFence.get()));
    }

    if (completedBeforeWait < targetValue)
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

        if (mFence->GetCompletedValue() == kDeviceRemovedFenceValue)
        {
            return conf::exp::unexpected(formatDeviceRemovedError(mFence.get()));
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
