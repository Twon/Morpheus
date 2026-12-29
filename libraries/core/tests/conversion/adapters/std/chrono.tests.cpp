#include "morpheus/core/conformance/date.hpp"
#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/conversion/adapters/std/chrono.hpp"

#include <catch2/catch_all.hpp>

#include <chrono>

namespace morpheus::conversion
{

TEST_CASE("Verify std::format specialisation for std::chrono::duration", "[morpheus.conversion.chrono.duration.formatter]")
{
    REQUIRE(conf::fmt::format("{}", std::chrono::nanoseconds{45}) == "45ns");
    auto const microseconds = conf::fmt::format("{}", std::chrono::microseconds{378});
    REQUIRE(microseconds.find("378") != std::string::npos);
    REQUIRE((microseconds.ends_with("us") || microseconds.ends_with("µs"))); // Check for both "us" and "µs" to accommodate different compiler versions
    REQUIRE(conf::fmt::format("{}", std::chrono::milliseconds{2}) == "2ms");
    REQUIRE(conf::fmt::format("{}", std::chrono::seconds{58}) == "58s");
    REQUIRE(conf::fmt::format("{}", std::chrono::minutes{42}) == "42min");
    REQUIRE(conf::fmt::format("{}", std::chrono::hours{5}) == "5h");
    REQUIRE(conf::fmt::format("{}", std::chrono::days{90}) == "90d");
}

TEST_CASE("Verify toString handling for std::chrono::duration types", "[morpheus.conversion.chrono.duration.toString]")
{
    REQUIRE(toString(std::chrono::nanoseconds{123}) == "123ns");
    REQUIRE(toString(std::chrono::microseconds{789}) == "789us");
    REQUIRE(toString(std::chrono::milliseconds{456}) == "456ms");
    REQUIRE(toString(std::chrono::seconds{60}) == "60s");
    REQUIRE(toString(std::chrono::minutes{15}) == "15min");
    REQUIRE(toString(std::chrono::hours{24}) == "24h");
    REQUIRE(toString(std::chrono::weeks{12}) == "12w");
    REQUIRE(toString(std::chrono::years{100}) == "100y");
    REQUIRE(toString(std::chrono::months{12}) == "12m");
}

TEST_CASE("Verify fromString handling for std::chrono::duration types", "[morpheus.conversion.chrono.duration.fromString]")
{
    REQUIRE(fromString<std::chrono::nanoseconds>("123ns").value() == std::chrono::nanoseconds{123});
    REQUIRE(fromString<std::chrono::microseconds>("789us").value() == std::chrono::microseconds{789});
    REQUIRE(fromString<std::chrono::milliseconds>("456ms").value() == std::chrono::milliseconds{456});
    REQUIRE(fromString<std::chrono::seconds>("60s").value() == std::chrono::seconds{60});
    REQUIRE(fromString<std::chrono::minutes>("15min").value() == std::chrono::minutes{15});
    REQUIRE(fromString<std::chrono::hours>("24h").value() == std::chrono::hours{24});
    REQUIRE(fromString<std::chrono::weeks>("12w").value() == std::chrono::weeks{12});
    REQUIRE(fromString<std::chrono::years>("100y").value() == std::chrono::years{100});
    REQUIRE(fromString<std::chrono::months>("12m").value() == std::chrono::months{12});
    REQUIRE_FALSE(fromString<std::chrono::nanoseconds>("99999999999999999999999999ns").has_value());
    REQUIRE(fromString<std::chrono::duration<bool>>("1s").value() == std::chrono::duration<bool>{true});
    REQUIRE_FALSE(fromString<std::chrono::duration<bool>>("99999999999999999999999999s").has_value());
}

TEST_CASE("Verify std::format specialisation for std::chrono::date", "[morpheus.conversion.chrono.date.formatter]")
{
    using namespace conf::date;
    REQUIRE(conf::fmt::format("{}", day{8}) == "08");
    REQUIRE(conf::fmt::format("{}", month{10}) == "Oct");
    REQUIRE(conf::fmt::format("{}", year{1980}) == "1980");
    REQUIRE(conf::fmt::format("{}", weekday{3}) == "Wed");
    REQUIRE(conf::fmt::format("{}", weekday_indexed{Wednesday[2]}) == "Wed[2]");
    REQUIRE(conf::fmt::format("{}", weekday_last{Monday[last]}) == "Mon[last]");
    REQUIRE(conf::fmt::format("{}", month_day{month{10}, day{8}}) == "Oct/08");
    REQUIRE(conf::fmt::format("{}", month_day_last{month{10}}) == "Oct/last");
    REQUIRE(conf::fmt::format("{}", month_weekday{month{10}, Wednesday[2]}) == "Oct/Wed[2]");
    REQUIRE(conf::fmt::format("{}", month_weekday_last{month{10}, Monday[last]}) == "Oct/Mon[last]");
    REQUIRE(conf::fmt::format("{}", year_month{year{1980}, month{10}}) == "1980/Oct");
    REQUIRE(conf::fmt::format("{}", year_month_day{year{1980}, month{10}, day{8}}) == "1980-10-08");
    REQUIRE(conf::fmt::format("{}", year_month_day_last{year{1980}, month_day_last{month{10}}}) == "1980/Oct/last");
    REQUIRE(conf::fmt::format("{}", year_month_weekday{year{1980}, month{10}, weekday_indexed{Wednesday[2]}}) == "1980/Oct/Wed[2]");
    REQUIRE(conf::fmt::format("{}", year_month_weekday_last{year{1980}, month{10}, weekday_last{Monday[last]}}) == "1980/Oct/Mon[last]");
#if MORPHEUS_CPP_LIB_CHRONO_FORMATTING
    REQUIRE_THROWS_AS(conf::fmt::format("{}", month_weekday{month{0}, Wednesday[2]}), conf::fmt::format_error);
    REQUIRE_THROWS_AS(conf::fmt::format("{}", month_weekday_last{month{13}, Monday[last]}), conf::fmt::format_error);
    REQUIRE_THROWS_AS(conf::fmt::format("{}", year_month_weekday{year{2023}, month{2}, Monday[5]}), conf::fmt::format_error);
#endif
}

TEST_CASE("Verify toString handling for std::chrono date types", "[morpheus.conversion.chrono.date.toString]")
{
    using namespace conf::date;
    REQUIRE(toString(day{8}) == "08");
    REQUIRE(toString(day{31}) == "31");
    REQUIRE(toString(month{1}) == "Jan");
    REQUIRE(toString(month{10}) == "Oct");
    REQUIRE(toString(month{12}) == "Dec");
    REQUIRE(toString(month{0}) == "00");
    REQUIRE(toString(month{13}) == "13");
    REQUIRE(toString(year{1980}) == "1980");
    REQUIRE(toString(year{5}) == "0005");
    REQUIRE(toString(year{0}) == "0000");
    REQUIRE(toString(year{-44}) == "-0044");
    REQUIRE(toString(weekday{0}) == "Sun");
    REQUIRE(toString(weekday{3}) == "Wed");
    REQUIRE(toString(weekday{6}) == "Sat");
    REQUIRE(toString(weekday{8}) == "8");
    REQUIRE(toString(weekday_indexed{Wednesday[2]}) == "Wed[2]");
    REQUIRE(toString(weekday_last{Monday[last]}) == "Mon[last]");
    REQUIRE(toString(month_day{month{10}, day{8}}) == "Oct/08");
    REQUIRE(toString(month_day_last{month{10}}) == "Oct/last");
    REQUIRE(toString(month_weekday{month{10}, Wednesday[2]}) == "Oct/Wed[2]");
    REQUIRE(toString(month_weekday_last{month{10}, Monday[last]}) == "Oct/Mon[last]");
    REQUIRE(toString(year_month{year{1980}, month{10}}) == "1980/Oct");
    REQUIRE(toString(year_month_day{year{1980}, month{10}, day{8}}) == "1980-10-08");
    REQUIRE(toString(year_month_day{year{2024}, month{2}, day{29}}) == "2024-02-29");
    REQUIRE(toString(year_month_day{year{-44}, month{3}, day{15}}) == "-0044-03-15");
    REQUIRE(toString(year_month_day_last{year{1980}, month_day_last{month{10}}}) == "1980/Oct/last");
    REQUIRE(toString(year_month_weekday{year{1980}, month{10}, Wednesday[2]}) == "1980/Oct/Wed[2]");
    REQUIRE(toString(year_month_weekday_last{year{1980}, month{10}, Monday[last]}) == "1980/Oct/Mon[last]");
}

TEST_CASE("Verify fromString handling for std::chrono date types", "[morpheus.conversion.chrono.date.fromString]")
{
    using namespace conf::date;
    REQUIRE(fromString<day>("01").value() == day{1});
    REQUIRE(fromString<day>("08").value() == day{8});
    REQUIRE(fromString<day>("31").value() == day{31});
    REQUIRE_FALSE(fromString<day>("00").has_value());
    REQUIRE_FALSE(fromString<day>("32").has_value());
    REQUIRE_FALSE(fromString<day>("264").has_value());
    REQUIRE_FALSE(fromString<day>("08x").has_value());
    REQUIRE_FALSE(fromString<day>("").has_value());
    REQUIRE_FALSE(fromString<day>("ab").has_value());

    REQUIRE(fromString<month>("Jan").value() == month{1});
    REQUIRE(fromString<month>("Oct").value() == month{10});
    REQUIRE(fromString<month>("Dec").value() == month{12});
    REQUIRE_FALSE(fromString<month>("Foo").has_value());
    REQUIRE_FALSE(fromString<month>("").has_value());

    REQUIRE(fromString<year>("1980").value() == year{1980});
    REQUIRE(fromString<year>("0005").value() == year{5});
    REQUIRE(fromString<year>("0000").value() == year{0});
    REQUIRE(fromString<year>("-0044").value() == year{-44});
    REQUIRE(fromString<year>("-32767").value() == year::min());
    REQUIRE(fromString<year>("32767").value() == year::max());
    REQUIRE_FALSE(fromString<year>("-32768").has_value());
    REQUIRE_FALSE(fromString<year>("32768").has_value());
    REQUIRE_FALSE(fromString<year>("99999").has_value());
    REQUIRE_FALSE(fromString<year>("-99999").has_value());
    REQUIRE_FALSE(fromString<year>("1980x").has_value());
    REQUIRE_FALSE(fromString<year>("").has_value());

    REQUIRE(fromString<weekday>("Sun").value() == weekday{0});
    REQUIRE(fromString<weekday>("Wed").value() == weekday{3});
    REQUIRE(fromString<weekday>("Sat").value() == weekday{6});
    REQUIRE_FALSE(fromString<weekday>("Funday").has_value());

    REQUIRE(fromString<weekday_indexed>("Wed[1]").value() == weekday_indexed{Wednesday[1]});
    REQUIRE(fromString<weekday_indexed>("Wed[2]").value() == weekday_indexed{Wednesday[2]});
    REQUIRE(fromString<weekday_indexed>("Wed[5]").value() == weekday_indexed{Wednesday[5]});
    REQUIRE_FALSE(fromString<weekday_indexed>("Foo[2]").has_value());
    REQUIRE_FALSE(fromString<weekday_indexed>("Wed[0]").has_value());
    REQUIRE_FALSE(fromString<weekday_indexed>("Wed[6]").has_value());
    REQUIRE_FALSE(fromString<weekday_indexed>("Wed[258]").has_value());
    REQUIRE_FALSE(fromString<weekday_indexed>("Wed[2x]").has_value());
    REQUIRE_FALSE(fromString<weekday_indexed>("Wed[2").has_value());
    REQUIRE_FALSE(fromString<weekday_indexed>("Wed2]").has_value());

    REQUIRE(fromString<weekday_last>("Mon[last]").value() == weekday_last{Monday[last]});
    REQUIRE_FALSE(fromString<weekday_last>("Mon[first]").has_value());
    REQUIRE_FALSE(fromString<weekday_last>("Foo[last]").has_value());

    REQUIRE(fromString<month_day>("Oct/08").value() == month_day{month{10}, day{8}});
    REQUIRE_FALSE(fromString<month_day>("Foo/08").has_value());
    REQUIRE_FALSE(fromString<month_day>("Oct/99").has_value());
    REQUIRE_FALSE(fromString<month_day>("Feb/30").has_value());
    REQUIRE_FALSE(fromString<month_day>("Oct-08").has_value());

    REQUIRE(fromString<month_day_last>("Oct/last").value() == month_day_last{month{10}});
    REQUIRE_FALSE(fromString<month_day_last>("Oct/first").has_value());
    REQUIRE_FALSE(fromString<month_day_last>("Foo/last").has_value());

    REQUIRE(fromString<month_weekday>("Oct/Wed[2]").value() == month_weekday{month{10}, Wednesday[2]});
    REQUIRE_FALSE(fromString<month_weekday>("Foo/Wed[2]").has_value());
    REQUIRE_FALSE(fromString<month_weekday>("Oct/Wed[9]").has_value());
    REQUIRE_FALSE(fromString<month_weekday>("Oct-Wed[2]").has_value());

    REQUIRE(fromString<month_weekday_last>("Oct/Mon[last]").value() == month_weekday_last{month{10}, Monday[last]});
    REQUIRE_FALSE(fromString<month_weekday_last>("Foo/Mon[last]").has_value());
    REQUIRE_FALSE(fromString<month_weekday_last>("Oct/Mon[1]").has_value());
    REQUIRE_FALSE(fromString<month_weekday_last>("Oct-Mon[last]").has_value());

    REQUIRE(fromString<year_month>("1980/Oct").value() == year_month{year{1980}, month{10}});
    REQUIRE_FALSE(fromString<year_month>("1980-Oct").has_value());
    REQUIRE_FALSE(fromString<year_month>("abc/Oct").has_value());
    REQUIRE_FALSE(fromString<year_month>("1980/Foo").has_value());

    REQUIRE(fromString<year_month_day>("1980-10-08").value() == year_month_day{year{1980}, month{10}, day{8}});
    REQUIRE(fromString<year_month_day>("1980-12-31").value() == year_month_day{year{1980}, month{12}, day{31}});
    REQUIRE(fromString<year_month_day>("-32767-01-01").value() == year_month_day{year::min(), month{1}, day{1}});
    REQUIRE(fromString<year_month_day>("32767-12-31").value() == year_month_day{year::max(), month{12}, day{31}});
    REQUIRE(fromString<year_month_day>("1-1-1").value() == year_month_day{year{1}, month{1}, day{1}});
    REQUIRE(fromString<year_month_day>("2024-02-29").value() == year_month_day{year{2024}, month{2}, day{29}});
    REQUIRE(fromString<year_month_day>("-0044-03-15").value() == year_month_day{year{-44}, month{3}, day{15}});
    REQUIRE_FALSE(fromString<year_month_day>("-32768-01-01").has_value());
    REQUIRE_FALSE(fromString<year_month_day>("32768-01-01").has_value());
    REQUIRE_FALSE(fromString<year_month_day>("1980-00-08").has_value());
    REQUIRE_FALSE(fromString<year_month_day>("1980-13-08").has_value());
    REQUIRE_FALSE(fromString<year_month_day>("1980-266-08").has_value());
    REQUIRE_FALSE(fromString<year_month_day>("1980-10-00").has_value());
    REQUIRE_FALSE(fromString<year_month_day>("1980-10-32").has_value());
    REQUIRE_FALSE(fromString<year_month_day>("1980-10-264").has_value());
    REQUIRE_FALSE(fromString<year_month_day>("1980-10-08x").has_value());
    REQUIRE_FALSE(fromString<year_month_day>("2023-02-29").has_value());
    REQUIRE_FALSE(fromString<year_month_day>("1980/10/08").has_value());
    REQUIRE_FALSE(fromString<year_month_day>("1980").has_value());
    REQUIRE_FALSE(fromString<year_month_day>("").has_value());

    REQUIRE(fromString<year_month_day_last>("1980/Oct/last").value() == year_month_day_last{year{1980}, month_day_last{month{10}}});
    REQUIRE_FALSE(fromString<year_month_day_last>("1980-Oct-last").has_value());
    REQUIRE_FALSE(fromString<year_month_day_last>("abc/Oct/last").has_value());
    REQUIRE_FALSE(fromString<year_month_day_last>("1980/Oct/first").has_value());

    REQUIRE(fromString<year_month_weekday>("1980/Oct/Wed[2]").value() == year_month_weekday{year{1980}, month{10}, Wednesday[2]});
    REQUIRE(fromString<year_month_weekday>("2024/Jan/Mon[5]").value() == year_month_weekday{year{2024}, month{1}, Monday[5]});
    REQUIRE_FALSE(fromString<year_month_weekday>("2023/Feb/Mon[5]").has_value());
    REQUIRE_FALSE(fromString<year_month_weekday>("abc/Oct/Wed[2]").has_value());
    REQUIRE_FALSE(fromString<year_month_weekday>("1980/Oct/Wed[0]").has_value());
    REQUIRE_FALSE(fromString<year_month_weekday>("1980-Oct-Wed[2]").has_value());

    REQUIRE(fromString<year_month_weekday_last>("1980/Oct/Mon[last]").value() == year_month_weekday_last{year{1980}, month{10}, Monday[last]});
    REQUIRE_FALSE(fromString<year_month_weekday_last>("abc/Oct/Mon[last]").has_value());
    REQUIRE_FALSE(fromString<year_month_weekday_last>("1980/Oct/Mon[1]").has_value());
    REQUIRE_FALSE(fromString<year_month_weekday_last>("1980-Oct-Mon[last]").has_value());
}

TEST_CASE("Verify toString handling for std::chrono::time_zone types", "[morpheus.conversion.chrono.time_zone.toString]")
{
    using namespace conf::date;
    REQUIRE(toString(*get_tzdb().locate_zone("Africa/Johannesburg")) == "Africa/Johannesburg");
    REQUIRE(toString(*get_tzdb().locate_zone("America/New_York")) == "America/New_York");
    REQUIRE(toString(*get_tzdb().locate_zone("Asia/Hong_Kong")) == "Asia/Hong_Kong");
    REQUIRE(toString(*get_tzdb().locate_zone("Europe/London")) == "Europe/London");
}

TEST_CASE("Verify fromString handling for std::chrono::time_zone types", "[morpheus.conversion.chrono.time_zone.fromString]")
{
    REQUIRE(fromString<conf::date::time_zone>("Africa/Johannesburg").value() == *conf::date::get_tzdb().locate_zone("Africa/Johannesburg"));
    REQUIRE(fromString<conf::date::time_zone>("America/New_York").value() == *conf::date::get_tzdb().locate_zone("America/New_York"));
    REQUIRE(fromString<conf::date::time_zone>("Asia/Hong_Kong").value() == *conf::date::get_tzdb().locate_zone("Asia/Hong_Kong"));
    REQUIRE(fromString<conf::date::time_zone>("Europe/London").value() == *conf::date::get_tzdb().locate_zone("Europe/London"));
    REQUIRE(!fromString<conf::date::time_zone>("Invalid").has_value());
}

} // namespace morpheus::conversion
