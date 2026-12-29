#pragma once

// IWYU pragma: always_keep
#include "morpheus/core/conformance/date.hpp"
#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/conversion/adapters/std/chrono.hpp"
#include "morpheus/core/meta/is_specialisation.hpp"
#include "morpheus/core/serialisation/concepts/read_serialisable.hpp"
#include "morpheus/core/serialisation/concepts/read_serialiser.hpp"
#include "morpheus/core/serialisation/concepts/write_serialisable.hpp"
#include "morpheus/core/serialisation/concepts/write_serialiser.hpp"

#include <chrono>
#include <concepts>
#include <cstdint>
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

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::day const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.serialise(static_cast<std::uint8_t>(static_cast<unsigned>(value)));
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::day> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        return conf::date::day{serialiser.template deserialise<std::uint8_t>()};
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::month const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.serialise(static_cast<std::uint8_t>(static_cast<unsigned>(value)));
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::month> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        return conf::date::month{serialiser.template deserialise<std::uint8_t>()};
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::year const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.serialise(static_cast<std::int16_t>(static_cast<int>(value)));
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::year> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        return conf::date::year{serialiser.template deserialise<std::int16_t>()};
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::weekday const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.serialise(static_cast<std::uint8_t>(value.c_encoding()));
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::weekday> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        return conf::date::weekday{serialiser.template deserialise<std::uint8_t>()};
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::weekday_indexed const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.writer().beginComposite();
        serialiser.serialise("weekday", static_cast<std::uint8_t>(value.weekday().c_encoding()));
        serialiser.serialise("index", static_cast<std::uint8_t>(value.index()));
        serialiser.writer().endComposite();
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::weekday_indexed> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        auto const composite = makeScopedComposite(serialiser.reader());
        auto const wd = serialiser.template deserialise<std::uint8_t>("weekday");
        auto const idx = serialiser.template deserialise<std::uint8_t>("index");
        return conf::date::weekday_indexed{conf::date::weekday{wd}, idx};
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::weekday_last const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.serialise(static_cast<std::uint8_t>(value.weekday().c_encoding()));
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::weekday_last> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        return conf::date::weekday_last{conf::date::weekday{serialiser.template deserialise<std::uint8_t>()}};
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::month_day const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.writer().beginComposite();
        serialiser.serialise("month", static_cast<std::uint8_t>(static_cast<unsigned>(value.month())));
        serialiser.serialise("day", static_cast<std::uint8_t>(static_cast<unsigned>(value.day())));
        serialiser.writer().endComposite();
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::month_day> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        auto const composite = makeScopedComposite(serialiser.reader());
        auto const m = serialiser.template deserialise<std::uint8_t>("month");
        auto const d = serialiser.template deserialise<std::uint8_t>("day");
        return conf::date::month_day{conf::date::month{m}, conf::date::day{d}};
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::month_day_last const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.serialise(static_cast<std::uint8_t>(static_cast<unsigned>(value.month())));
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::month_day_last> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        return conf::date::month_day_last{conf::date::month{serialiser.template deserialise<std::uint8_t>()}};
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::month_weekday const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.writer().beginComposite();
        serialiser.serialise("month", static_cast<std::uint8_t>(static_cast<unsigned>(value.month())));
        serialiser.serialise("weekday", static_cast<std::uint8_t>(value.weekday_indexed().weekday().c_encoding()));
        serialiser.serialise("index", static_cast<std::uint8_t>(value.weekday_indexed().index()));
        serialiser.writer().endComposite();
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::month_weekday> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        auto const composite = makeScopedComposite(serialiser.reader());
        auto const m = serialiser.template deserialise<std::uint8_t>("month");
        auto const wd = serialiser.template deserialise<std::uint8_t>("weekday");
        auto const idx = serialiser.template deserialise<std::uint8_t>("index");
        return conf::date::month_weekday{
            conf::date::month{m},
            conf::date::weekday_indexed{conf::date::weekday{wd}, idx}
        };
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::month_weekday_last const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.writer().beginComposite();
        serialiser.serialise("month", static_cast<std::uint8_t>(static_cast<unsigned>(value.month())));
        serialiser.serialise("weekday", static_cast<std::uint8_t>(value.weekday_last().weekday().c_encoding()));
        serialiser.writer().endComposite();
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::month_weekday_last> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        auto const composite = makeScopedComposite(serialiser.reader());
        auto const m = serialiser.template deserialise<std::uint8_t>("month");
        auto const wd = serialiser.template deserialise<std::uint8_t>("weekday");
        return conf::date::month_weekday_last{conf::date::month{m}, conf::date::weekday_last{conf::date::weekday{wd}}};
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::year_month const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.writer().beginComposite();
        serialiser.serialise("year", static_cast<std::int16_t>(static_cast<int>(value.year())));
        serialiser.serialise("month", static_cast<std::uint8_t>(static_cast<unsigned>(value.month())));
        serialiser.writer().endComposite();
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::year_month> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        auto const composite = makeScopedComposite(serialiser.reader());
        auto const y = serialiser.template deserialise<std::int16_t>("year");
        auto const m = serialiser.template deserialise<std::uint8_t>("month");
        return conf::date::year_month{conf::date::year{y}, conf::date::month{m}};
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::year_month_day const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.writer().beginComposite();
        serialiser.serialise("year", static_cast<std::int16_t>(static_cast<int>(value.year())));
        serialiser.serialise("month", static_cast<std::uint8_t>(static_cast<unsigned>(value.month())));
        serialiser.serialise("day", static_cast<std::uint8_t>(static_cast<unsigned>(value.day())));
        serialiser.writer().endComposite();
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::year_month_day> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        auto const composite = makeScopedComposite(serialiser.reader());
        auto const y = serialiser.template deserialise<std::int16_t>("year");
        auto const m = serialiser.template deserialise<std::uint8_t>("month");
        auto const d = serialiser.template deserialise<std::uint8_t>("day");
        return conf::date::year_month_day{conf::date::year{y}, conf::date::month{m}, conf::date::day{d}};
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::year_month_day_last const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.writer().beginComposite();
        serialiser.serialise("year", static_cast<std::int16_t>(static_cast<int>(value.year())));
        serialiser.serialise("month", static_cast<std::uint8_t>(static_cast<unsigned>(value.month())));
        serialiser.writer().endComposite();
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::year_month_day_last> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        auto const composite = makeScopedComposite(serialiser.reader());
        auto const y = serialiser.template deserialise<std::int16_t>("year");
        auto const m = serialiser.template deserialise<std::uint8_t>("month");
        return conf::date::year_month_day_last{conf::date::year{y}, conf::date::month_day_last{conf::date::month{m}}};
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::year_month_weekday const& value)
{
    if (serialiser.writer().isTextual())
    {
        if (!value.ok())
        {
            throw conf::fmt::format_error("Invalid year_month_weekday");
        }
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.writer().beginComposite();
        serialiser.serialise("year", static_cast<std::int16_t>(static_cast<int>(value.year())));
        serialiser.serialise("month", static_cast<std::uint8_t>(static_cast<unsigned>(value.month())));
        serialiser.serialise("weekday", static_cast<std::uint8_t>(value.weekday_indexed().weekday().c_encoding()));
        serialiser.serialise("index", static_cast<std::uint8_t>(value.weekday_indexed().index()));
        serialiser.writer().endComposite();
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::year_month_weekday> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        auto const composite = makeScopedComposite(serialiser.reader());
        auto const y = serialiser.template deserialise<std::int16_t>("year");
        auto const m = serialiser.template deserialise<std::uint8_t>("month");
        auto const wd = serialiser.template deserialise<std::uint8_t>("weekday");
        auto const idx = serialiser.template deserialise<std::uint8_t>("index");
        return conf::date::year_month_weekday{
            conf::date::year{y},
            conf::date::month{m},
            conf::date::weekday_indexed{conf::date::weekday{wd}, idx}
        };
    }
}

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, conf::date::year_month_weekday_last const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(conversion::toString(value));
    }
    else
    {
        serialiser.writer().beginComposite();
        serialiser.serialise("year", static_cast<std::int16_t>(static_cast<int>(value.year())));
        serialiser.serialise("month", static_cast<std::uint8_t>(static_cast<unsigned>(value.month())));
        serialiser.serialise("weekday", static_cast<std::uint8_t>(value.weekday_last().weekday().c_encoding()));
        serialiser.writer().endComposite();
    }
}

template <concepts::ReadSerialiser Serialiser, std::same_as<conf::date::year_month_weekday_last> T>
T deserialise(Serialiser& serialiser, std::type_identity<T>)
{
    if (serialiser.reader().isTextual())
    {
        return conversion::fromString<T>(serialiser.template deserialise<std::string>()).value();
    }
    else
    {
        auto const composite = makeScopedComposite(serialiser.reader());
        auto const y = serialiser.template deserialise<std::int16_t>("year");
        auto const m = serialiser.template deserialise<std::uint8_t>("month");
        auto const wd = serialiser.template deserialise<std::uint8_t>("weekday");
        return conf::date::year_month_weekday_last{conf::date::year{y}, conf::date::month{m}, conf::date::weekday_last{conf::date::weekday{wd}}};
    }
}

} // namespace morpheus::serialisation::detail
