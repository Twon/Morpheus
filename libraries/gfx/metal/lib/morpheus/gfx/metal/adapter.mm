#include <morpheus/gfx/metal/adapter.hpp>

#import <Metal/Metal.h>

namespace morpheus::gfx::metal
{

Adapter::Adapter(std::string name, std::uint64_t const id, bool const isLowPower, bool const isRemovable, std::uint64_t const memory)
    : mName(std::move(name))
    , mId(id)
    , mIsLowPower(isLowPower)
    , mIsRemovable(isRemovable)
    , mMemory(memory)
{}

auto Adapter::getVideoModes(Monitor const& monitor) const -> std::vector<VideoMode>
{
    return gfx::enumerateVideoModes(monitor);
}

auto enumerateAdapters() -> std::vector<Adapter>
{
    std::vector<Adapter> adapters;
    @autoreleasepool
    {
        NSArray<id<MTLDevice>>* devices = MTLCopyAllDevices();
        if (devices == nil || devices.count == 0)
        {
            id<MTLDevice> defaultDev = MTLCreateSystemDefaultDevice();
            if (defaultDev != nil)
            {
                devices = @[ defaultDev ];
            }
        }

        if (devices != nil)
        {
            for (id<MTLDevice> dev in devices)
            {
                std::string const name = dev.name.length > 0 ? [dev.name UTF8String] : "Unknown Apple Metal Device";
                std::uint64_t const id = dev.registryID;
                bool const isLowPower = dev.isLowPower;
                bool const isRemovable = dev.isRemovable;
                std::uint64_t const mem = dev.recommendedMaxWorkingSetSize;

                adapters.emplace_back(name, id, isLowPower, isRemovable, mem);
            }
        }
    }

    return adapters;
}

} // namespace morpheus::gfx::metal
