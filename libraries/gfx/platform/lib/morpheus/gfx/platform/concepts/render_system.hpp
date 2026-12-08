#pragma once

#include "morpheus/core/conformance/expected.hpp"
#include "morpheus/core/meta/concepts/copyable.hpp"
#include "morpheus/gfx/platform/concepts/adapter.hpp"
#include "morpheus/gfx/platform/concepts/render_window.hpp"
#include "morpheus/gfx/platform/render_window.hpp"

#include <concepts>
#include <string>
#include <string_view>

namespace morpheus::gfx::concepts
{

/*! \concept render_system
        A render system provides an abstraction to a platform's graphics hardware.  Such hardware
        is typically accessed via an API which abstracts direct access to the hardware in user
        space within an application.  The render system is the top level abstraction of such an
        API and supports the creation of all graphics primitives needed to access the functionality
        of the hardware.
 */
template <typename T>
concept RenderSystem = requires {
    typename T::Window;
    requires RenderWindow<typename T::Window>;
    typename T::Adapter;
    requires Adapter<typename T::Adapter>;
} && requires(T const& t, typename T::Window::WindowHandle handle, gfx::WindowConfig const& config) {
    { T::getGraphicsApi() } -> std::same_as<std::string_view>;
    { T::getGraphicsApiDescription() } -> std::same_as<std::string_view>;
    { T::enumerateAdapters() } -> AdapterRange;

    { t.createWindow(config) } -> std::same_as<conf::exp::expected<typename T::Window, std::string>>;
    { t.createWindow(handle, config) } -> std::same_as<conf::exp::expected<typename T::Window, std::string>>;

    //    requires !meta::Copyable<T>;
    //    { t.adapters() } -> AdapterRange;

    //    { t.beginFrame() } -> std::same_as<void>;
    //    { t.endFrame() } -> std::same_as<void>;
};

} // namespace morpheus::gfx::concepts
