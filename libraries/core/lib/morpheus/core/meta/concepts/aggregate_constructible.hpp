#pragma once

#include "morpheus/core/meta/concepts/aggregate.hpp"
#include "morpheus/core/meta/concepts/constructible.hpp"
#include "morpheus/core/meta/detail/aggregate.hpp"
#include <type_traits>
#include <utility>

namespace morpheus::meta::concepts
{

/// \concept AggregateConstructableWithNArgs
///     Ensures a type is a aggregate and constructible from a given number of arguments.
template <typename T, std::size_t N>
concept AggregateConstructableWithNArgs = detail::AggregateConstructibleFromIndicies<T, std::make_index_sequence<N>>::value;

} // namespace morpheus::meta::concepts
