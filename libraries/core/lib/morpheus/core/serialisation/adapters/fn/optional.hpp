#pragma once

// IWYU pragma: always_keep
#include "morpheus/core/meta/is_specialisation.hpp"
#include "morpheus/core/serialisation/concepts/read_serialisable.hpp"
#include "morpheus/core/serialisation/concepts/read_serialiser.hpp"
#include "morpheus/core/serialisation/concepts/write_serialisable.hpp"
#include "morpheus/core/serialisation/concepts/write_serialiser.hpp"

#include <fn/optional.hpp>


#include <type_traits>

namespace morpheus::serialisation::detail
{

template <typename T>
concept IsFnOptional = meta::IsSpecialisationOf<fn::optional, T>;

template <concepts::WriteSerialiser Serialiser, concepts::WriteSerialisable T>
void serialise(Serialiser& serialiser, fn::optional<T> const& value)
{
    serialiser.writer().beginNullable(!value);
    if (value) [[likely]]
        serialiser.serialise(*value);
    serialiser.writer().endNullable();
}

template <concepts::ReadSerialiser Serialiser, IsFnOptional T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    auto const nullable = makeScopedNullable(serialiser.reader());
    if (nullable.value())
        return fn::optional<typename T::value_type>();
    else
        return fn::optional<typename T::value_type>(serialiser.template deserialise<typename T::value_type>());
}

} // namespace morpheus::serialisation::detail
