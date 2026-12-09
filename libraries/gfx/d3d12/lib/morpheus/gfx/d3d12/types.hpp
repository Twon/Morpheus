#pragma once

#include "morpheus/core/conformance/expected.hpp"
#include "morpheus/gfx/d3d12/prerequisites.hpp"

#include <d3d12.h>

#include <memory>

namespace morpheus::gfx::d3d12
{

/// \struct ComDeleter
///     Fuctor to use as the deleter type with std::unique_ptr when storing COM types.
struct ComDeleter
{
    template <typename T>
    void operator()(T* p) const noexcept
    {
        if (p)
        {
            p->Release();
        }
    }
};

/// \using DXGIExpected
///     An alias for an expected which take any value type, but returns an unexpected HRESULT type.
///
template <typename T>
using DXGIExpected = conf::exp::expected<T, HRESULT>;

/// \using DXGIFactory
///     A RAII wrapper for the IDXGIFactory6 interface.
using DXGIFactory = std::unique_ptr<IDXGIFactory6, ComDeleter>;

/// \using DXGIFactory4
///     A RAII wrapper for the IDXGIFactory4 interface.
using DXGIFactory4 = std::unique_ptr<IDXGIFactory4, ComDeleter>;

/// \using DXGIFactory5
///     A RAII wrapper for the IDXGIFactory5 interface.
using DXGIFactory5 = std::unique_ptr<IDXGIFactory5, ComDeleter>;

/// \using DXGIOutput
///     A RAII wrapper for the IDXGIOutput interface.
using DXGIOutput = std::unique_ptr<IDXGIOutput, ComDeleter>;

/*! \typedef DXGIAdapter
        A RAII wrapper for the IDXGIAdapter1 interface.
 */
using DXGIAdapter = std::unique_ptr<IDXGIAdapter1, ComDeleter>;

/// \using DXGISwapChain1
///     A RAII wrapper for the IDXGISwapChain1 interface.
using DXGISwapChain1 = std::unique_ptr<IDXGISwapChain1, ComDeleter>;

/// \using DXGISwapChain
///     A RAII wrapper for the IDXGISwapChain3 interface.
using DXGISwapChain = std::unique_ptr<IDXGISwapChain3, ComDeleter>;

/// \using D3D12Device
///     A RAII wrapper for the ID3D12Device interface.
using D3D12Device = std::unique_ptr<ID3D12Device, ComDeleter>;

/// \using D3D12CommandQueue
///     A RAII wrapper for the ID3D12CommandQueue interface.
using D3D12CommandQueue = std::unique_ptr<ID3D12CommandQueue, ComDeleter>;

/// \using D3D12Fence
///     A RAII wrapper for the ID3D12Fence interface.
using D3D12Fence = std::unique_ptr<ID3D12Fence, ComDeleter>;

/// \using D3D12Resource
///     A RAII wrapper for the ID3D12Resource interface.
using D3D12Resource = std::unique_ptr<ID3D12Resource, ComDeleter>;

} // namespace morpheus::gfx::d3d12
