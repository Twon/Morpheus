#include <morpheus/core/conformance/format.hpp>
#include <morpheus/core/conformance/outptr.hpp>
#include <morpheus/gfx/d3d12/adapter.hpp>
#include <morpheus/gfx/d3d12/render_system.hpp>
#include <morpheus/gfx/d3d12/types.hpp>
#include <morpheus/gfx/platform/win32/error.hpp>

#include <d3d12.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace morpheus::gfx::d3d12
{

namespace
{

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

/// Creates a DXGI 1.4 factory used for adapter enumeration, WARP fallback, and swap chain creation.
/// \return An expected containing the newly created IDXGIFactory4, or a formatted error message on failure.
[[nodiscard]] auto createDXGIFactory() -> conf::exp::expected<DXGIFactory4, std::string>
{
    DXGIFactory4 factory;
    HRESULT const hr = CreateDXGIFactory2(0u, __uuidof(IDXGIFactory4), conf::ptr::out_ptr(factory));
    if (FAILED(hr))
    {
        return conf::exp::unexpected(formatHResultError("Failed to create DXGI factory", hr));
    }
    return factory;
}

/// Creates a DirectX 12 device on the specified adapter, attempting feature level 12.0 and falling back to 11.0.
/// \param[in] adapter
///     Target DXGI adapter, or nullptr to select the system default adapter.
/// \return An expected containing the newly created ID3D12Device, or a formatted error message on failure.
[[nodiscard]] auto createD3D12Device(IDXGIAdapter* const adapter) -> conf::exp::expected<D3D12Device, std::string>
{
    D3D12Device device;
    HRESULT hr = D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_12_0, __uuidof(ID3D12Device), conf::ptr::out_ptr(device));
    if (FAILED(hr))
    {
        hr = D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), conf::ptr::out_ptr(device));
    }
    if (FAILED(hr))
    {
        return conf::exp::unexpected(formatHResultError("Failed to create D3D12 device", hr));
    }
    return device;
}

/// Creates a normal-priority DirectX 12 direct command queue suitable for rendering and DXGI swap chain presentation.
/// \param[in] device
///     Active DirectX 12 device on which to create the command queue.
/// \return An expected containing the newly created ID3D12CommandQueue, or a formatted error message on failure.
[[nodiscard]] auto createDirectCommandQueue(ID3D12Device* const device) -> conf::exp::expected<D3D12CommandQueue, std::string>
{
    D3D12_COMMAND_QUEUE_DESC const queueDesc{
        .Type = D3D12_COMMAND_LIST_TYPE_DIRECT,
        .Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL,
        .Flags = D3D12_COMMAND_QUEUE_FLAG_NONE,
        .NodeMask = 0u,
    };

    D3D12CommandQueue commandQueue;
    HRESULT const hr = device->CreateCommandQueue(&queueDesc, __uuidof(ID3D12CommandQueue), conf::ptr::out_ptr(commandQueue));
    if (FAILED(hr))
    {
        return conf::exp::unexpected(formatHResultError("Failed to create D3D12 direct command queue", hr));
    }
    return commandQueue;
}

} // namespace

RenderSystem::RenderSystem(DXGIFactory4 factory, D3D12Device device, D3D12CommandQueue commandQueue) noexcept
    : mFactory(std::move(factory))
    , mDevice(std::move(device))
    , mCommandQueue(std::move(commandQueue))
{}

auto RenderSystem::operator=(RenderSystem&& rhs) noexcept -> RenderSystem&
{
    if (this != &rhs)
    {
        // Release in reverse dependency order before taking ownership of rhs resources.
        mCommandQueue.reset();
        mDevice.reset();
        mFactory.reset();

        mFactory = std::move(rhs.mFactory);
        mDevice = std::move(rhs.mDevice);
        mCommandQueue = std::move(rhs.mCommandQueue);
    }
    return *this;
}

auto RenderSystem::create() -> conf::exp::expected<RenderSystem, std::string>
{
    auto factoryResult = createDXGIFactory();
    if (!factoryResult)
    {
        return conf::exp::unexpected(std::move(factoryResult).error());
    }

    auto deviceResult = createD3D12Device(nullptr);
    if (!deviceResult)
    {
        DXGIAdapter warpAdapter;
        HRESULT const warpHr = factoryResult.value()->EnumWarpAdapter(__uuidof(IDXGIAdapter1), conf::ptr::out_ptr(warpAdapter));
        if (FAILED(warpHr))
        {
            return conf::exp::unexpected(std::move(deviceResult).error());
        }
        deviceResult = createD3D12Device(warpAdapter.get());
        if (!deviceResult)
        {
            return conf::exp::unexpected(std::move(deviceResult).error());
        }
    }

    auto queueResult = createDirectCommandQueue(deviceResult.value().get());
    if (!queueResult)
    {
        return conf::exp::unexpected(std::move(queueResult).error());
    }

    return RenderSystem(std::move(factoryResult).value(), std::move(deviceResult).value(), std::move(queueResult).value());
}

auto RenderSystem::create(Adapter const& adapter) -> conf::exp::expected<RenderSystem, std::string>
{
    if (!adapter.dxgiAdapter())
    {
        return conf::exp::unexpected(std::string{"Cannot create D3D12 RenderSystem: adapter is empty."});
    }

    auto factoryResult = createDXGIFactory();
    if (!factoryResult)
    {
        return conf::exp::unexpected(std::move(factoryResult).error());
    }

    auto deviceResult = createD3D12Device(adapter.dxgiAdapter().get());
    if (!deviceResult)
    {
        return conf::exp::unexpected(std::move(deviceResult).error());
    }

    auto queueResult = createDirectCommandQueue(deviceResult.value().get());
    if (!queueResult)
    {
        return conf::exp::unexpected(std::move(queueResult).error());
    }

    return RenderSystem(std::move(factoryResult).value(), std::move(deviceResult).value(), std::move(queueResult).value());
}

auto RenderSystem::createWindow(Window::Config const& config) const -> Window::Expected
{
    return createWindow(config, Window::SwapChainOptions{});
}

auto RenderSystem::createWindow(Window::Config const& config, Window::SwapChainOptions const& swapChainOptions) const -> Window::Expected
{
    return Window::create(mFactory.get(), mDevice.get(), mCommandQueue.get(), config, swapChainOptions);
}

auto RenderSystem::createWindow(Window::WindowHandle const handle, Window::Config const& config) const -> Window::Expected
{
    return createWindow(handle, config, Window::SwapChainOptions{});
}

auto RenderSystem::createWindow(Window::WindowHandle const handle, Window::Config const& config, Window::SwapChainOptions const& swapChainOptions) const
    -> Window::Expected
{
    return Window::create(mFactory.get(), mDevice.get(), mCommandQueue.get(), handle, config, swapChainOptions);
}

} // namespace morpheus::gfx::d3d12
