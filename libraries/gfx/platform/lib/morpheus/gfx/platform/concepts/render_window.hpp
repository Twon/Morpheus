#pragma once

#include "morpheus/core/conformance/ranges.hpp"
#include "morpheus/gfx/platform/monitor.hpp"

#include <fn/optional.hpp>

#include <concepts>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace morpheus::gfx::concepts
{

/// \concept RenderWindow
///     Constrains platform and graphics-API render windows to a consistent cross-platform interface.
/// \par Moved-from state
///     Implementations are move-only and must remain in a safe, well-defined empty state after being moved from:
///     destroying, reassigning, or invoking query/control methods (`visible()`, `hasFocus()`, `drawableWidth()`,
///     `drawableHeight()`, `show()`, `resize()`, `run()`, `getHandle()`) on a moved-from window must safely no-op
///     or return neutral defaults without dereferencing a null OS handle.
template <typename T>
concept RenderWindow = requires(T t, T const ct) {
    typename T::WindowHandle;
    typename T::Config;
    { ct.name() } -> std::convertible_to<std::string_view>;
    { ct.width() } -> std::convertible_to<std::uint32_t>;
    { ct.height() } -> std::convertible_to<std::uint32_t>;
    { ct.colourDepth() } -> std::convertible_to<std::uint32_t>;
    { ct.startX() } -> std::convertible_to<std::uint32_t>;
    { ct.startY() } -> std::convertible_to<std::uint32_t>;
    { ct.refreshRate() } -> std::convertible_to<std::uint32_t>;
    { ct.fullScreen() } -> std::same_as<bool>;
    { ct.monitor() } -> std::convertible_to<fn::optional<Monitor> const&>;
    { ct.visible() } -> std::same_as<bool>;
    { ct.hasFocus() } -> std::same_as<bool>;
    { ct.backingScaleFactor() } -> std::convertible_to<double>;
    { ct.drawableWidth() } -> std::convertible_to<std::uint32_t>;
    { ct.drawableHeight() } -> std::convertible_to<std::uint32_t>;
    { ct.getHandle() } -> std::same_as<typename T::WindowHandle>;
    { t.show() } -> std::same_as<void>;
    { t.resize() } -> std::same_as<void>;
    { t.run() } -> std::same_as<void>;
    requires !std::is_copy_constructible_v<T>;
    requires !std::is_copy_assignable_v<T>;
    requires std::is_move_constructible_v<T>;
    requires std::is_move_assignable_v<T>;
    requires !std::is_convertible_v<T&&, T>;
};

} // namespace morpheus::gfx::concepts
