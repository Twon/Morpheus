#pragma once

#include "morpheus/application/po/adapters/enum.hpp"
#include <morpheus/core/base/platform.hpp>

#if (MORPHEUS_RENDER_SYSTEM_DIRECT_X12)
    #include <morpheus/gfx/d3d12/render_system.hpp>
#endif // #if (MORPHEUS_RENDER_SYSTEM_DIRECT_X12)

#if (MORPHEUS_RENDER_SYSTEM_METAL)
    #include <morpheus/gfx/metal/render_system.hpp>
#endif // #if (MORPHEUS_RENDER_SYSTEM_METAL)

#if (MORPHEUS_RENDER_SYSTEM_OPENGL4)
    #include <morpheus/gfx/gl4/render_system.hpp>
    #include <morpheus/gfx/gl4/traits.hpp>
#endif // #if (MORPHEUS_RENDER_SYSTEM_OPENGL4)

#if (MORPHEUS_RENDER_SYSTEM_VULKAN)
    #include <morpheus/gfx/vulkan/render_system.hpp>
#endif // #if (MORPHEUS_RENDER_SYSTEM_VULKAN)

#include <boost/hana.hpp>
#include <boost/hana/map.hpp>
#include <boost/hana/pair.hpp>
#include <boost/hana/tuple.hpp>

#include <cstdint>
#include <type_traits>

namespace boost::program_options
{
class options_description;
}

namespace morpheus::vis
{

/// \enum API
///     Enumerate type describing the underlying graphics API for available render systems.
enum class API : std::uint32_t
{
    D3D12,
    Metal,
    OpenGL4,
    Vulkan
};

/// \var RenderSystemType
///     Template variable taking a non-type template parameter which is an integral type describing the render systems
///     underlying API.
template <auto Type>
constexpr auto RenderSystemType = boost::hana::type_c<boost::hana::integral_constant<std::remove_const_t<decltype(Type)>, Type>>;

/// \class RenderSystemFactory
///     The render system factory manages the available render systems for a target system.
///     Supported render systems can be queried and specific type can be instantiated to
///     render visualalisation with.
class RenderSystemFactory
{
public:
    /// \name Life cycle
    ///@{
    /*!

     */
    RenderSystemFactory() = default;
    ///@}

    /// Register command line program options for render system selection.
    /// \param[in,out] options
    ///     The boost program options description to add options to.
    auto addOptions(boost::program_options::options_description& options) -> void;

    /// Get the currently active graphics API.
    /// \return The active graphics API.
    [[nodiscard]] auto getActiveAPI() const noexcept -> API { return mActiveApi; }

    /// Returns a map of the available rendering systems to their respective underlying graphics APIs.
    /// \return A compile-time boost::hana map from API tag to RenderSystem type.
    static constexpr auto availableAPIs()
    {
        namespace hana = boost::hana;

        struct NullRenderSystemAPI
        {};
        constexpr auto map = hana::make_map(hana::make_pair(hana::type_c<NullRenderSystemAPI>, hana::type_c<void>)
#if (MORPHEUS_RENDER_SYSTEM_METAL)
                                                ,
                                            hana::make_pair(RenderSystemType<API::Metal>, hana::type_c<gfx::metal::RenderSystem>)
#endif
#if (MORPHEUS_RENDER_SYSTEM_DIRECT_X12)
                                                ,
                                            hana::make_pair(RenderSystemType<API::D3D12>, hana::type_c<gfx::d3d12::RenderSystem>)
#endif
#if (MORPHEUS_RENDER_SYSTEM_OPENGL4)
                                                ,
                                            hana::make_pair(RenderSystemType<API::OpenGL4>, hana::type_c<gfx::gl4::RenderSystem<gfx::gl4::GL4Traits>>)
#endif
#if (MORPHEUS_RENDER_SYSTEM_VULKAN)
                                                ,
                                            hana::make_pair(RenderSystemType<API::Vulkan>, hana::type_c<gfx::vulkan::RenderSystem>)
#endif
        );

        return hana::erase_key(map, hana::type_c<NullRenderSystemAPI>);
    }

    /// Dispatch a runtime graphics API value to a visitor receiving the compile-time RenderSystem type tag.
    /// \tparam Visitor
    ///     Callable invoked with `boost::hana::type_c<RenderSystem>` when \p api is available.
    /// \param[in] api
    ///     The graphics API to look up among the compiled render systems.
    /// \param[in] visitor
    ///     Visitor invoked if a matching render system is available.
    /// \return True if a matching compiled render system was found and \p visitor was invoked, false otherwise.
    template <typename Visitor>
    static auto visit(API const api, Visitor&& visitor) -> bool
    {
        bool matched = false;
        boost::hana::for_each(availableAPIs(),
                              [&](auto const& pair)
                              {
                                  if (matched)
                                  {
                                      return;
                                  }
                                  auto const key = boost::hana::first(pair);
                                  auto const value = boost::hana::second(pair);
                                  using KeyType = typename decltype(key)::type;
                                  if (KeyType::value == api)
                                  {
                                      matched = true;
                                      visitor(value);
                                  }
                              });
        return matched;
    }

private:
    // using APIMap = std::invoke_result_t<decltype(&RenderSystemFactory::availableAPIs)() >;

    // constexpr static auto renderSystemAPIs = availableAPIs();

    API mActiveApi = API::Vulkan;
};

} // namespace morpheus::vis
