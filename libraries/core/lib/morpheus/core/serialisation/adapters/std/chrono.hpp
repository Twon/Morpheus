#pragma once

// IWYU pragma: always_keep
#include "morpheus/core/conformance/date.hpp"
#include "morpheus/core/conversion/adapters/std/chrono.hpp"
#include "morpheus/core/meta/is_specialisation.hpp"
#include "morpheus/core/serialisation/concepts/read_serialisable.hpp"
#include "morpheus/core/serialisation/concepts/read_serialiser.hpp"
#include "morpheus/core/serialisation/concepts/write_serialisable.hpp"
#include "morpheus/core/serialisation/concepts/write_serialiser.hpp"

#include <chrono>
#include <functional>
#include <string>
#include <type_traits>

namespace morpheus::serialisation::detail
{

template <typename T>
concept IsStdChronoDuration = meta::IsSpecialisationOf<std::chrono::duration, T>;

template <concepts::WriteSerialiser Serialiser, typename Rep, typename Period>
void serialise(Serialiser& serialiser, std::chrono::duration<Rep, Period> const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
// Actually this is a libc++ issue and not exclusively Clang.
#if (MORPHEUS_IS_CLANG_COMPILER)
        // Clang stores std::chrono::duration::rep as a "long long",
        // but std::int64_t is defined as "long" on 64-bit architectures.
        // so if we don't cast it we don't find the appropriate writer handler.
        serialiser.serialise(static_cast<std::int64_t>(value.count()));
#else
        serialiser.serialise(value.count());
#endif // (MORPHEUS_IS_CLANG_COMPILER)
    }
}

template <concepts::ReadSerialiser Serialiser, IsStdChronoDuration T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        return T{serialiser.template deserialise<typename T::rep>()};
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::time_zone const& value)
{
    serialiser.serialise(value.name());
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::time_zone> T>
auto deserialise(Serialiser& serialiser, std::type_identity<T>) -> std::reference_wrapper<conf::date::time_zone const>
{
    return std::cref(*conf::date::locate_zone(serialiser.template deserialise<std::string>()));
}

} // namespace morpheus::serialisation::detail
