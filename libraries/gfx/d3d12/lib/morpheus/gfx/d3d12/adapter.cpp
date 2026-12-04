#include "morpheus/core/conformance/expected.hpp"
#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/conformance/outptr.hpp"
#include "morpheus/core/conformance/ranges.hpp"
#include "morpheus/gfx/d3d12/adapter.hpp"
#include "morpheus/gfx/d3d12/exceptions.hpp"
#include "morpheus/gfx/d3d12/types.hpp"
#include "morpheus/gfx/d3d12/verify.hpp"

#include <d3d12.h>

#include <libassert/assert.hpp>

#include <wrl/client.h>

#include <cstddef>
#include <exception>
#include <string_view>
#include <utility>

namespace morpheus::gfx::d3d12
{

template <typename T>
void throwOnError(DXGIExpected<T> const& e)
{
    if (!e)
    {
        throwD3D12Exception("HRESULT: 0x{:08X} - ", static_cast<uint32_t>(e.error()), getLastErrorMessage());
    }
}

/// \param[in] e The expected type from which to throw the unexpected state or return the valid value.
/// \tparam T The expected type in the DXGIExpected.
/// \return The expect value type if not in an error state.
template <typename T>
T throwOrUnwrap(DXGIExpected<T>&& e)
{
    throwOnError(e);
    return std::move(*e);
}

namespace
{

auto createDXGIFactory() -> DXGIExpected<DXGIFactory>
{
    DXGIFactory dxgiFactory;
    HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1), conf::ptr::out_ptr(dxgiFactory));
    if (FAILED(hr))
        return conf::exp::unexpected(hr);
    return dxgiFactory;
}

auto getAdapterDescription(DXGIAdapter const& adapter) -> DXGIExpected<DXGI_ADAPTER_DESC1>
{
    DXGI_ADAPTER_DESC1 desc{};
    HRESULT hr = adapter->GetDesc1(&desc);
    if (FAILED(hr))
        return conf::exp::unexpected(hr);
    return desc;
}

auto getOutputModes(DXGIOutput const& output) -> DXGIExpected<std::vector<DXGI_MODE_DESC>>
{
    UINT numModes = 0;
    HRESULT hr = output->GetDisplayModeList(DXGI_FORMAT_R8G8B8A8_UNORM, 0, &numModes, nullptr);
    if (FAILED(hr))
        return conf::exp::unexpected(hr);

    if (numModes == 0)
        return std::vector<DXGI_MODE_DESC>{};

    std::vector<DXGI_MODE_DESC> displayModes(numModes);
    hr = output->GetDisplayModeList(DXGI_FORMAT_R8G8B8A8_UNORM, 0, &numModes, displayModes.data());
    if (FAILED(hr))
        return conf::exp::unexpected(hr);
    return displayModes;
}

auto matchesMonitorName(std::wstring_view const deviceName, std::string_view const monitorName) noexcept -> bool
{
    if (deviceName.size() != monitorName.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < deviceName.size(); ++i)
    {
        if (deviceName[i] != static_cast<wchar_t>(static_cast<unsigned char>(monitorName[i])))
        {
            return false;
        }
    }
    return true;
}

auto getOutputModes(DXGIAdapter const& adapter, Monitor const& monitor)
{
    DXGIOutput output;
    std::vector<DXGI_MODE_DESC> displayModes;

    if (monitor.name().empty())
    {
        return displayModes;
    }

    for (UINT outputCount = 0; SUCCEEDED(adapter->EnumOutputs(outputCount, conf::ptr::out_ptr(output))); ++outputCount)
    {
        DXGI_OUTPUT_DESC outputDesc{};
        if (FAILED(output->GetDesc(&outputDesc)))
        {
            continue;
        }
        if (!matchesMonitorName(outputDesc.DeviceName, monitor.name()))
        {
            continue;
        }

        auto outputDisplayModes = getOutputModes(output);
        if (!outputDisplayModes)
        {
            continue;
        }
        displayModes.insert(displayModes.end(), std::make_move_iterator(outputDisplayModes->begin()), std::make_move_iterator(outputDisplayModes->end()));
        break;
    }

    return displayModes;
}

} // namespace

Adapter::Adapter(DXGIAdapter dxgiAdapter)
    : mDxgiAdapter(std::move(dxgiAdapter))
    , mDescription(throwOrUnwrap(getAdapterDescription(mDxgiAdapter)))
{}

[[nodiscard]] Vendor Adapter::vendor() const noexcept
{
    return vendorFromPciId(mDescription.VendorId).value_or(Vendor::Unknown);
}

auto Adapter::getVideoModes(Monitor const& monitor) const -> std::vector<VideoMode>
{
    if (!mDxgiAdapter)
    {
        return gfx::enumerateVideoModes(monitor);
    }

    std::vector<VideoMode> modes;
    for (auto const& desc : getOutputModes(mDxgiAdapter, monitor))
    {
        std::uint16_t const refreshRate = desc.RefreshRate.Denominator > 0
                                              ? static_cast<std::uint16_t>(desc.RefreshRate.Numerator / desc.RefreshRate.Denominator)
                                              : static_cast<std::uint16_t>(60u);
        VideoMode const vm{static_cast<std::uint16_t>(desc.Width), static_cast<std::uint16_t>(desc.Height), 32, refreshRate};
        if (conf::ranges::find(modes, vm) == modes.end())
        {
            modes.push_back(vm);
        }
    }
    conf::ranges::sort(modes);
    return modes;
}

concurrency::Generator<Adapter> enumerateAdapters()
{
    auto const dxgiFactory = createDXGIFactory();
    if (!dxgiFactory)
    {
        co_return;
    }

    DXGIAdapter pDXGIAdapter;
    for (UINT adapterId = 0; SUCCEEDED((*dxgiFactory)->EnumAdapters1(adapterId, conf::ptr::out_ptr(pDXGIAdapter))); ++adapterId)
    {
        // See if the adapter support the minimum level required by Direct 3D 12
        if (FAILED(D3D12CreateDevice(pDXGIAdapter.get(), D3D_FEATURE_LEVEL_12_0, _uuidof(ID3D12Device), nullptr)))
        {
            continue;
        }

        co_yield Adapter(std::move(pDXGIAdapter));
    }
}

} // namespace morpheus::gfx::d3d12
