#pragma once

// IWYU pragma: always_keep
#include "morpheus/core/base/compiler.hpp"
#include "morpheus/core/conformance/date.hpp"
#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/conversion/string.hpp"

#include <ctll.hpp>
#include <ctre.hpp>

#include <array>
#include <charconv>
#include <cstdint>
#include <string_view>
#include <system_error>

/// \def MORPHEUS_CPP_LIB_CHRONO_FORMATTING
///   Ensures that std::format support for std::chrono is implemented as specified in
///  https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2018/p0355r7.html
#define MORPHEUS_CPP_LIB_CHRONO_FORMATTING                                                      \
    (((MORPHEUS_COMPILER == MORPHEUS_VISUALSTUDIO_COMPILER) && (__cpp_lib_chrono < 201907L)) || \
     ((MORPHEUS_COMPILER == MORPHEUS_GNUC_COMPILER) && (MORPHEUS_COMP_VER < 140000000)) ||      \
     ((MORPHEUS_COMPILER == MORPHEUS_CLANG_COMPILER) && (MORPHEUS_COMP_VER < 2300000000)) ||    \
     ((MORPHEUS_COMPILER == MORPHEUS_APPLE_CLANG_COMPILER) && (MORPHEUS_COMP_VER < 150000000)))

#if MORPHEUS_CPP_LIB_CHRONO_FORMATTING

/// Specialisation of the formatter for std::chrono::day.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::day>
{
    /// The presentation type for day formatting.
    char presentation = 'd';

    /// Parse the format specifier for day.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    /// Format the day as a string.
    /// \param day The day to format.
    /// \param ctx The format context.
    /// \return An iterator to the end of the formatted output.
    auto format(morpheus::conf::date::day const& day, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(ctx.out(), "{:02d}"sv, static_cast<unsigned>(day));
    }
};

/// Specialisation of the formatter for std::chrono::month.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::month>
{
    /// Parse the format specifier for month.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator
    {
        auto pos = std::begin(ctx);
        while (pos != std::end(ctx) && *pos != '}')
        {
            auto c = *pos;
            if (c != '%')
            {
                ++pos;    // LCOV_EXCL_LINE
                continue; // LCOV_EXCL_LINE
            }

            pos++; // Skip %
            if (pos == std::end(ctx))
                throw morpheus::conf::fmt::format_error("Invalid format"); // LCOV_EXCL_LINE

            c = *pos;
            switch (c)
            {
            case 'm':
                monthAsDecimal = true;
                break;
            }

            ++pos;
        }
        return pos;
    }

    /// Format the month as a string.
    /// \param month The month to format.
    /// \param ctx The format context.
    /// \return An iterator to the end of the formatted output.
    /// \note If monthAsDecimal is true, the month is formatted as a decimal number (1-12), otherwise it is formatted as a three-letter abbreviation.
    auto format(morpheus::conf::date::month const& month, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        if (monthAsDecimal)
        {
            return morpheus::conf::fmt::format_to(ctx.out(), "{:02d}"sv, static_cast<unsigned>(month));
        }
        return morpheus::conf::fmt::format_to(ctx.out(), "{}"sv, months[static_cast<unsigned>(month) - 1]);
    }

    bool monthAsDecimal = false;
    static constexpr std::array<std::string_view, 12> months = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
};

/// Specialisation of the formatter for std::chrono::year.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::year>
{
    /// Parse the format specifier for year.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    /// Format the year as a string.
    auto format(morpheus::conf::date::year const& year, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(ctx.out(), "{}"sv, static_cast<int>(year));
    }
};

/// Specialisation of the formatter for std::chrono::weekday.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::weekday>
{
    /// Parse the format specifier for weekday.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    auto format(morpheus::conf::date::weekday const& day, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(ctx.out(), "{}"sv, weekdays[day.c_encoding()]);
    }

    static constexpr std::array<std::string_view, 7> weekdays = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
};

/// Specialisation of the formatter for std::chrono::weekday_indexed.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::weekday_indexed> : morpheus::conf::fmt::formatter<morpheus::conf::date::weekday>
{
    /// Parse the format specifier for weekday_indexed.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    /// Format the weekday_indexed as a string.
    /// \param day The weekday_indexed to format.
    /// \param ctx The format context.
    /// \return An iterator to the end of the formatted output.
    auto format(morpheus::conf::date::weekday_indexed const& day, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(ctx.out(), "{}[{}]"sv, weekdays[day.weekday().c_encoding()], day.index());
    }
};

/// Specialisation of the formatter for std::chrono::weekday_last.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::weekday_last> : morpheus::conf::fmt::formatter<morpheus::conf::date::weekday>
{
    /// Parse the format specifier for weekday_last.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    /// Format the weekday_last as a string.
    /// \param day The weekday_last to format.
    /// \param ctx The format context.
    /// \return An iterator to the end of the formatted output.
    auto format(morpheus::conf::date::weekday_last const& day, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(ctx.out(), "{}[last]"sv, weekdays[day.weekday().c_encoding()]);
    }
};

/// Specialisation of the formatter for std::chrono::month_day.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::month_day> : morpheus::conf::fmt::formatter<morpheus::conf::date::month>
{
    /// Parse the format specifier for month_day.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    /// Format the month_day as a string.
    /// \param month_day The month_day to format.
    /// \param ctx The format context.
    /// \return An iterator to the end of the formatted output.
    auto format(morpheus::conf::date::month_day const& month_day, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(ctx.out(), "{}/{}"sv, months[static_cast<unsigned>(month_day.month()) - 1], month_day.day());
    }
};

/// Specialisation of the formatter for std::chrono::month_day_last.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::month_day_last> : morpheus::conf::fmt::formatter<morpheus::conf::date::month>
{
    /// Parse the format specifier for month_day_last.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    /// Format the month_day_last as a string.
    /// \param month_day The month_day_last to format.
    /// \param ctx The format context.
    /// \return An iterator to the end of the formatted output.
    auto format(morpheus::conf::date::month_day_last const& month_day, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(ctx.out(), "{}/last"sv, months[static_cast<unsigned>(month_day.month()) - 1]);
    }
};

/// Specialisation of the formatter for std::chrono::month_weekday.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::month_weekday> : morpheus::conf::fmt::formatter<morpheus::conf::date::month>
{
    /// Parse the format specifier for month_weekday.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    /// Format the month_weekday as a string.
    /// \param month_weekday The month_weekday to format.
    /// \param ctx The format context.
    /// \return An iterator to the end of the formatted output.
    auto format(morpheus::conf::date::month_weekday const& month_weekday, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(ctx.out(), "{}/{}"sv, months[static_cast<unsigned>(month_weekday.month()) - 1], month_weekday.weekday_indexed());
    }
};

/// Specialisation of the formatter for std::chrono::month_weekday_last.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::month_weekday_last> : morpheus::conf::fmt::formatter<morpheus::conf::date::month>
{
    /// Parse the format specifier for month_weekday_last.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    /// Format the month_weekday_last as a string.
    /// \param month_weekday The month_weekday_last to format.
    /// \param ctx The format context.
    /// \return An iterator to the end of the formatted output.
    auto format(morpheus::conf::date::month_weekday_last const& month_weekday, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(ctx.out(), "{}/{}"sv, months[static_cast<unsigned>(month_weekday.month()) - 1], month_weekday.weekday_last());
    }
};

/// Specialisation of the formatter for std::chrono::year_month.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::year_month> : morpheus::conf::fmt::formatter<morpheus::conf::date::month>
{
    /// Parse the format specifier for year_month.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    /// Format the year_month as a string.
    /// \param year_month The year_month to format.
    /// \param ctx The format context.
    /// \return An iterator to the end of the formatted output.
    auto format(morpheus::conf::date::year_month const& year_month, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(ctx.out(), "{}/{}"sv, static_cast<int>(year_month.year()), months[static_cast<unsigned>(year_month.month()) - 1]);
    }
};

/// Specialisation of the formatter for std::chrono::year_month_day.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::year_month_day> : morpheus::conf::fmt::formatter<morpheus::conf::date::month>
{
    /// Parse the format specifier for year_month_day.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    /// Format the year_month_day as a string.
    /// \param year_month_day The year_month_day to format.
    /// \param ctx The format context.
    /// \return An iterator to the end of the formatted output.
    auto format(morpheus::conf::date::year_month_day const& year_month_day, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(ctx.out(), "{}-{:%m}-{}"sv, year_month_day.year(), year_month_day.month(), year_month_day.day());
    }
};

/// Specialisation of the formatter for std::chrono::year_month_day_last.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::year_month_day_last> : morpheus::conf::fmt::formatter<morpheus::conf::date::month>
{
    /// Parse the format specifier for year_month_day_last.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    /// Format the year_month_day_last as a string.
    /// \param year_month_day The year_month_day_last to format.
    /// \param ctx The format context.
    /// \return An iterator to the end of the formatted output.
    auto format(morpheus::conf::date::year_month_day_last const& year_month_day, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(ctx.out(), "{}/{}/last"sv, year_month_day.year(), months[static_cast<unsigned>(year_month_day.month()) - 1]);
    }
};

/// Specialisation of the formatter for std::chrono::year_month_weekday.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::year_month_weekday> : morpheus::conf::fmt::formatter<morpheus::conf::date::month>
{
    /// Parse the format specifier for year_month_weekday.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    /// Format the year_month_weekday as a string.
    /// \param year_month_weekday The year_month_weekday to format.
    /// \param ctx The format context.
    /// \return An iterator to the end of the formatted string.
    auto format(morpheus::conf::date::year_month_weekday const& year_month_weekday, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(ctx.out(),
                                              "{}/{}/{}"sv,
                                              year_month_weekday.year(),
                                              months[static_cast<unsigned>(year_month_weekday.month()) - 1],
                                              year_month_weekday.weekday_indexed());
    }
};

/// Specialisation of the formatter for std::chrono::year_month_weekday_last.
template <>
struct morpheus::conf::fmt::formatter<morpheus::conf::date::year_month_weekday_last> : morpheus::conf::fmt::formatter<morpheus::conf::date::month>
{
    /// Parse the format specifier for year_month_weekday_last.
    /// \param ctx The format parse context.
    /// \return An iterator to the end of the parsed format specifier.
    constexpr auto parse(format_parse_context& ctx) -> format_parse_context::iterator { return std::begin(ctx); }

    /// Format the year_month_weekday_last as a string.
    /// \param year_month_weekday The year_month_weekday_last to format.
    /// \param ctx The format context.
    /// \return An iterator to the end of the formatted output.
    auto format(morpheus::conf::date::year_month_weekday_last const& year_month_weekday, format_context& ctx) const -> format_context::iterator
    {
        using namespace std::literals;
        return morpheus::conf::fmt::format_to(
            ctx.out(), "{}/{}/{}"sv, year_month_weekday.year(), year_month_weekday.month(), year_month_weekday.weekday_last());
    }
};

#endif // MORPHEUS_CPP_LIB_CHRONO_FORMATTING

namespace morpheus::conversion
{

/// A specialisation of the class template customisation point to provide conversion between
/// std::chrono::duration and string representations.
template <typename Rep, typename Period>
struct StringConverter<std::chrono::duration<Rep, Period>>
{
    /// Convert a std::chrono::duration to its string representation.
    /// \param value The std::chrono::duration to convert.
    /// \return A string representation of the std::chrono::duration.
    /// \note The string representation is the count of the duration in the specified period, followed by the period's unit (e.g., "5s", "10ms").
    static std::string toString(std::chrono::duration<Rep, Period> const value)
    {
        if constexpr (std::is_same_v<Period, std::micro>)
        {
            return conf::fmt::format("{}us", value.count());
        }
        else if constexpr (std::is_same_v<Period, std::chrono::minutes::period>)
        {
            return conf::fmt::format("{}min", value.count());
        }
        else if constexpr (std::is_same_v<Period, std::chrono::days::period>)
        {
            return conf::fmt::format("{}d", value.count());
        }
        else if constexpr (std::is_same_v<Period, std::chrono::weeks::period>)
        {
            return conf::fmt::format("{}w", value.count());
        }
        else if constexpr (std::is_same_v<Period, std::chrono::years::period>)
        {
            return conf::fmt::format("{}y", value.count());
        }
        else if constexpr (std::is_same_v<Period, std::chrono::months::period>)
        {
            return conf::fmt::format("{}m", value.count());
        }
        else
        {
            return conf::fmt::format("{}", value);
        }
    }

    /// Convert a string representation to a std::chrono::duration.
    /// \param value The string representation to convert.
    /// \return An expected containing the std::chrono::duration if the conversion was successful, or an unexpected error if it failed.
    /// \note The string representation should be in the format of a count followed by the period's unit (e.g., "5s", "10ms").
    static constexpr conf::exp::expected<std::chrono::duration<Rep, Period>, std::string_view> fromString(std::string_view const value)
    {
        constexpr auto matchString = []<ctll::fixed_string T>(auto const searchStr) -> conf::exp::expected<std::chrono::duration<Rep, Period>, std::string_view>
        {
            if (auto m = ctre::match<T>(searchStr))
            {
                auto const digits = m.template get<1>().to_view();
                if constexpr (requires(Rep& out) { std::from_chars(digits.data(), digits.data() + digits.size(), out); })
                {
                    Rep parsed{};
                    auto const [ptr, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), parsed);
                    if (ec == std::errc{} && ptr == digits.data() + digits.size())
                    {
                        return std::chrono::duration<Rep, Period>(parsed);
                    }
                }
                else
                {
                    std::int64_t parsed{};
                    auto const [ptr, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), parsed);
                    if (ec == std::errc{} && ptr == digits.data() + digits.size())
                    {
                        return std::chrono::duration<Rep, Period>(static_cast<Rep>(parsed));
                    }
                }
                return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::duration"});
            }
            else
            {
                return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::duration"});
            }
        };

        if constexpr (std::is_same_v<Period, std::nano>)
        {
            return matchString.template operator()<ctll::fixed_string("(\\d+)ns")>(value);
        }
        else if constexpr (std::is_same_v<Period, std::micro>)
        {
            return matchString.template operator()<ctll::fixed_string("(\\d+)us")>(value);
        }
        else if constexpr (std::is_same_v<Period, std::milli>)
        {
            return matchString.template operator()<ctll::fixed_string("(\\d+)ms")>(value);
        }
        else if constexpr (std::is_same_v<Period, std::chrono::seconds::period>)
        {
            return matchString.template operator()<ctll::fixed_string("(\\d+)s")>(value);
        }
        else if constexpr (std::is_same_v<Period, std::chrono::minutes::period>)
        {
            return matchString.template operator()<ctll::fixed_string("(\\d+)min")>(value);
        }
        else if constexpr (std::is_same_v<Period, std::chrono::hours::period>)
        {
            return matchString.template operator()<ctll::fixed_string("(\\d+)h")>(value);
        }
        else if constexpr (std::is_same_v<Period, std::chrono::days::period>)
        {
            return matchString.template operator()<ctll::fixed_string("(\\d+)d")>(value);
        }
        else if constexpr (std::is_same_v<Period, std::chrono::weeks::period>)
        {
            return matchString.template operator()<ctll::fixed_string("(\\d+)w")>(value);
        }
        else if constexpr (std::is_same_v<Period, std::chrono::months::period>)
        {
            return matchString.template operator()<ctll::fixed_string("(\\d+)m")>(value);
        }
        else if constexpr (std::is_same_v<Period, std::chrono::years::period>)
        {
            return matchString.template operator()<ctll::fixed_string("(\\d+)y")>(value);
        }
        else
        {
            return matchString.template operator()<ctll::fixed_string("(\\d+)")>(value);
        }
    }
};

/// A specialisation of the class template customisation point to provide conversion between time zone and
/// string representations.
template <>
struct StringConverter<conf::date::time_zone>
{
    /// Convert a conf::date::time_zone to its string representation.
    /// \param value The conf::date::time_zone to convert.
    /// \return A string representation of the conf::date::time_zone, which is the name of the time zone.
    static std::string toString(conf::date::time_zone const& value) { return std::string(value.name()); }

    /// Convert a string representation to a conf::date::time_zone.
    /// \param value The string representation to convert.
    /// \return An expected containing the conf::date::time_zone if the conversion was successful, or an unexpected error if it failed.
    /// \note The string representation should be the name of the time zone as defined in the IANA Time Zone Database.
    static conf::exp::expected<std::reference_wrapper<conf::date::time_zone const>, std::string> fromString(std::string_view const value)
    {
        try
        {
            auto const timezone = conf::date::get_tzdb().locate_zone(value);
            return std::cref(*timezone);
        }
        catch (std::runtime_error const& e)
        {
            return conf::exp::unexpected(conf::fmt::format("Unable to locate timezone, encountered error: {}", e.what()));
        }
    }
};

namespace detail
{

inline constexpr std::array<std::string_view, 12> kMonthNames = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
inline constexpr std::array<std::string_view, 7> kWeekdayNames = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

template <std::integral T>
constexpr conf::exp::expected<T, std::string_view> parseDateInteger(std::string_view const value, std::string_view const errorMessage)
{
    if (value.empty())
    {
        return conf::exp::unexpected(errorMessage);
    }
    T parsed{};
    auto const* const end = value.data() + value.size();
    auto const [ptr, ec] = std::from_chars(value.data(), end, parsed);
    if (ec != std::errc{} || ptr != end)
    {
        return conf::exp::unexpected(errorMessage);
    }
    return parsed;
}

inline std::string formatYear(conf::date::year const value)
{
    auto const y = static_cast<int>(value);
    if (y < 0)
    {
        return conf::fmt::format("-{:04d}", -y);
    }
    return conf::fmt::format("{:04d}", y);
}

inline std::string formatMonth(conf::date::month const value)
{
    if (value.ok())
    {
        return std::string(kMonthNames[static_cast<unsigned>(value) - 1U]);
    }
    return conf::fmt::format("{:02d}", static_cast<unsigned>(value));
}

inline std::string formatDay(conf::date::day const value)
{
    return conf::fmt::format("{:02d}", static_cast<unsigned>(value));
}

inline std::string formatWeekday(conf::date::weekday const value)
{
    if (value.ok())
    {
        return std::string(kWeekdayNames[value.c_encoding()]);
    }
    return conf::fmt::format("{}", value.c_encoding());
}

} // namespace detail

/// StringConverter specialisation for conf::date::day.
template <>
struct StringConverter<conf::date::day>
{
    static std::string toString(conf::date::day const value) { return detail::formatDay(value); }

    static constexpr conf::exp::expected<conf::date::day, std::string_view> fromString(std::string_view const value)
    {
        auto const parsed = detail::parseDateInteger<unsigned>(value, "Unable to parse std::chrono::day");
        if (!parsed)
        {
            return conf::exp::unexpected(parsed.error());
        }
        auto const result = conf::date::day{*parsed};
        if (!result.ok())
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::day"});
        }
        return result;
    }
};

/// StringConverter specialisation for conf::date::month.
template <>
struct StringConverter<conf::date::month>
{
    static std::string toString(conf::date::month const value) { return detail::formatMonth(value); }

    static constexpr conf::exp::expected<conf::date::month, std::string_view> fromString(std::string_view const value)
    {
        for (std::size_t i = 0; i < detail::kMonthNames.size(); ++i)
        {
            if (value == detail::kMonthNames[i])
            {
                return conf::date::month{static_cast<unsigned>(i + 1U)};
            }
        }
        return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::month"});
    }
};

/// StringConverter specialisation for conf::date::year.
template <>
struct StringConverter<conf::date::year>
{
    static std::string toString(conf::date::year const value) { return detail::formatYear(value); }

    static constexpr conf::exp::expected<conf::date::year, std::string_view> fromString(std::string_view const value)
    {
        auto const parsed = detail::parseDateInteger<int>(value, "Unable to parse std::chrono::year");
        if (!parsed)
        {
            return conf::exp::unexpected(parsed.error());
        }
        if (*parsed < static_cast<int>(conf::date::year::min()) || *parsed > static_cast<int>(conf::date::year::max()))
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year"});
        }
        auto const result = conf::date::year{*parsed};
        if (!result.ok())
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year"});
        }
        return result;
    }
};

/// StringConverter specialisation for conf::date::weekday.
template <>
struct StringConverter<conf::date::weekday>
{
    static std::string toString(conf::date::weekday const value) { return detail::formatWeekday(value); }

    static constexpr conf::exp::expected<conf::date::weekday, std::string_view> fromString(std::string_view const value)
    {
        for (std::size_t i = 0; i < detail::kWeekdayNames.size(); ++i)
        {
            if (value == detail::kWeekdayNames[i])
            {
                return conf::date::weekday{static_cast<unsigned>(i)};
            }
        }
        return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::weekday"});
    }
};

/// StringConverter specialisation for conf::date::weekday_indexed.
template <>
struct StringConverter<conf::date::weekday_indexed>
{
    static std::string toString(conf::date::weekday_indexed const value)
    {
        return conf::fmt::format("{}[{}]", detail::formatWeekday(value.weekday()), value.index());
    }

    static constexpr conf::exp::expected<conf::date::weekday_indexed, std::string_view> fromString(std::string_view const value)
    {
        if (!value.ends_with(']'))
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::weekday_indexed"});
        }
        auto const openBracket = value.find('[');
        if (openBracket == std::string_view::npos)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::weekday_indexed"});
        }
        auto const wd = StringConverter<conf::date::weekday>::fromString(value.substr(0, openBracket));
        if (!wd)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::weekday_indexed"});
        }
        auto const idx =
            detail::parseDateInteger<unsigned>(value.substr(openBracket + 1, value.size() - openBracket - 2), "Unable to parse std::chrono::weekday_indexed");
        if (!idx)
        {
            return conf::exp::unexpected(idx.error());
        }
        auto const result = conf::date::weekday_indexed{*wd, *idx};
        if (!result.ok())
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::weekday_indexed"});
        }
        return result;
    }
};

/// StringConverter specialisation for conf::date::weekday_last.
template <>
struct StringConverter<conf::date::weekday_last>
{
    static std::string toString(conf::date::weekday_last const value) { return conf::fmt::format("{}[last]", detail::formatWeekday(value.weekday())); }

    static constexpr conf::exp::expected<conf::date::weekday_last, std::string_view> fromString(std::string_view const value)
    {
        constexpr std::string_view suffix = "[last]";
        if (!value.ends_with(suffix))
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::weekday_last"});
        }
        auto const wd = StringConverter<conf::date::weekday>::fromString(value.substr(0, value.size() - suffix.size()));
        if (!wd)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::weekday_last"});
        }
        return conf::date::weekday_last{*wd};
    }
};

/// StringConverter specialisation for conf::date::month_day.
template <>
struct StringConverter<conf::date::month_day>
{
    static std::string toString(conf::date::month_day const value)
    {
        return conf::fmt::format("{}/{}", detail::formatMonth(value.month()), detail::formatDay(value.day()));
    }

    static constexpr conf::exp::expected<conf::date::month_day, std::string_view> fromString(std::string_view const value)
    {
        auto const sep = value.find('/');
        if (sep == std::string_view::npos)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::month_day"});
        }
        auto const m = StringConverter<conf::date::month>::fromString(value.substr(0, sep));
        auto const d = StringConverter<conf::date::day>::fromString(value.substr(sep + 1));
        if (!m || !d)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::month_day"});
        }
        auto const result = conf::date::month_day{*m, *d};
        if (!result.ok())
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::month_day"});
        }
        return result;
    }
};

/// StringConverter specialisation for conf::date::month_day_last.
template <>
struct StringConverter<conf::date::month_day_last>
{
    static std::string toString(conf::date::month_day_last const value) { return conf::fmt::format("{}/last", detail::formatMonth(value.month())); }

    static constexpr conf::exp::expected<conf::date::month_day_last, std::string_view> fromString(std::string_view const value)
    {
        constexpr std::string_view suffix = "/last";
        if (!value.ends_with(suffix))
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::month_day_last"});
        }
        auto const m = StringConverter<conf::date::month>::fromString(value.substr(0, value.size() - suffix.size()));
        if (!m)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::month_day_last"});
        }
        return conf::date::month_day_last{*m};
    }
};

/// StringConverter specialisation for conf::date::month_weekday.
template <>
struct StringConverter<conf::date::month_weekday>
{
    static std::string toString(conf::date::month_weekday const value)
    {
        return conf::fmt::format("{}/{}", detail::formatMonth(value.month()), StringConverter<conf::date::weekday_indexed>::toString(value.weekday_indexed()));
    }

    static constexpr conf::exp::expected<conf::date::month_weekday, std::string_view> fromString(std::string_view const value)
    {
        auto const sep = value.find('/');
        if (sep == std::string_view::npos)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::month_weekday"});
        }
        auto const m = StringConverter<conf::date::month>::fromString(value.substr(0, sep));
        auto const wi = StringConverter<conf::date::weekday_indexed>::fromString(value.substr(sep + 1));
        if (!m || !wi)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::month_weekday"});
        }
        return conf::date::month_weekday{*m, *wi};
    }
};

/// StringConverter specialisation for conf::date::month_weekday_last.
template <>
struct StringConverter<conf::date::month_weekday_last>
{
    static std::string toString(conf::date::month_weekday_last const value)
    {
        return conf::fmt::format("{}/{}", detail::formatMonth(value.month()), StringConverter<conf::date::weekday_last>::toString(value.weekday_last()));
    }

    static constexpr conf::exp::expected<conf::date::month_weekday_last, std::string_view> fromString(std::string_view const value)
    {
        auto const sep = value.find('/');
        if (sep == std::string_view::npos)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::month_weekday_last"});
        }
        auto const m = StringConverter<conf::date::month>::fromString(value.substr(0, sep));
        auto const wl = StringConverter<conf::date::weekday_last>::fromString(value.substr(sep + 1));
        if (!m || !wl)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::month_weekday_last"});
        }
        return conf::date::month_weekday_last{*m, *wl};
    }
};

/// StringConverter specialisation for conf::date::year_month.
template <>
struct StringConverter<conf::date::year_month>
{
    static std::string toString(conf::date::year_month const value)
    {
        return conf::fmt::format("{}/{}", detail::formatYear(value.year()), detail::formatMonth(value.month()));
    }

    static constexpr conf::exp::expected<conf::date::year_month, std::string_view> fromString(std::string_view const value)
    {
        auto const sep = value.find('/');
        if (sep == std::string_view::npos)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year_month"});
        }
        auto const y = StringConverter<conf::date::year>::fromString(value.substr(0, sep));
        auto const m = StringConverter<conf::date::month>::fromString(value.substr(sep + 1));
        if (!y || !m)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year_month"});
        }
        return conf::date::year_month{*y, *m};
    }
};

/// StringConverter specialisation for conf::date::year_month_day.
template <>
struct StringConverter<conf::date::year_month_day>
{
    static std::string toString(conf::date::year_month_day const value)
    {
        return conf::fmt::format("{}-{:02d}-{}", detail::formatYear(value.year()), static_cast<unsigned>(value.month()), detail::formatDay(value.day()));
    }

    static constexpr conf::exp::expected<conf::date::year_month_day, std::string_view> fromString(std::string_view const value)
    {
        if (value.size() < 5)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year_month_day"});
        }
        auto const firstDash = value.find('-', 1);
        if (firstDash == std::string_view::npos)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year_month_day"});
        }
        auto const secondDash = value.find('-', firstDash + 1);
        if (secondDash == std::string_view::npos)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year_month_day"});
        }
        auto const y = StringConverter<conf::date::year>::fromString(value.substr(0, firstDash));
        auto const mVal =
            detail::parseDateInteger<unsigned>(value.substr(firstDash + 1, secondDash - firstDash - 1), "Unable to parse std::chrono::year_month_day");
        auto const d = StringConverter<conf::date::day>::fromString(value.substr(secondDash + 1));
        if (!y || !mVal || !d)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year_month_day"});
        }
        auto const m = conf::date::month{*mVal};
        auto const result = conf::date::year_month_day{*y, m, *d};
        if (!result.ok())
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year_month_day"});
        }
        return result;
    }
};

/// StringConverter specialisation for conf::date::year_month_day_last.
template <>
struct StringConverter<conf::date::year_month_day_last>
{
    static std::string toString(conf::date::year_month_day_last const value)
    {
        return conf::fmt::format("{}/{}", detail::formatYear(value.year()), StringConverter<conf::date::month_day_last>::toString(value.month_day_last()));
    }

    static constexpr conf::exp::expected<conf::date::year_month_day_last, std::string_view> fromString(std::string_view const value)
    {
        auto const sep = value.find('/');
        if (sep == std::string_view::npos)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year_month_day_last"});
        }
        auto const y = StringConverter<conf::date::year>::fromString(value.substr(0, sep));
        auto const mdl = StringConverter<conf::date::month_day_last>::fromString(value.substr(sep + 1));
        if (!y || !mdl)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year_month_day_last"});
        }
        return conf::date::year_month_day_last{*y, *mdl};
    }
};

/// StringConverter specialisation for conf::date::year_month_weekday.
template <>
struct StringConverter<conf::date::year_month_weekday>
{
    static std::string toString(conf::date::year_month_weekday const value)
    {
        return conf::fmt::format("{}/{}/{}",
                                 detail::formatYear(value.year()),
                                 detail::formatMonth(value.month()),
                                 StringConverter<conf::date::weekday_indexed>::toString(value.weekday_indexed()));
    }

    static constexpr conf::exp::expected<conf::date::year_month_weekday, std::string_view> fromString(std::string_view const value)
    {
        auto const sep = value.find('/');
        if (sep == std::string_view::npos)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year_month_weekday"});
        }
        auto const y = StringConverter<conf::date::year>::fromString(value.substr(0, sep));
        auto const mw = StringConverter<conf::date::month_weekday>::fromString(value.substr(sep + 1));
        if (!y || !mw)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year_month_weekday"});
        }
        return conf::date::year_month_weekday{*y, mw->month(), mw->weekday_indexed()};
    }
};

/// StringConverter specialisation for conf::date::year_month_weekday_last.
template <>
struct StringConverter<conf::date::year_month_weekday_last>
{
    static std::string toString(conf::date::year_month_weekday_last const value)
    {
        return conf::fmt::format("{}/{}/{}",
                                 detail::formatYear(value.year()),
                                 detail::formatMonth(value.month()),
                                 StringConverter<conf::date::weekday_last>::toString(value.weekday_last()));
    }

    static constexpr conf::exp::expected<conf::date::year_month_weekday_last, std::string_view> fromString(std::string_view const value)
    {
        auto const sep = value.find('/');
        if (sep == std::string_view::npos)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year_month_weekday_last"});
        }
        auto const y = StringConverter<conf::date::year>::fromString(value.substr(0, sep));
        auto const mwl = StringConverter<conf::date::month_weekday_last>::fromString(value.substr(sep + 1));
        if (!y || !mwl)
        {
            return conf::exp::unexpected(std::string_view{"Unable to parse std::chrono::year_month_weekday_last"});
        }
        return conf::date::year_month_weekday_last{*y, mwl->month(), mwl->weekday_last()};
    }
};

} // namespace morpheus::conversion
