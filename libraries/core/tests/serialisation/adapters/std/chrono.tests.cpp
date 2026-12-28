#include "morpheus/core/base/compiler.hpp"
#include "morpheus/core/conformance/date.hpp"
#include "morpheus/core/serialisation/adapters/std/chrono.hpp"
#include "morpheus/core/serialisation/mock/reader.hpp"
#include "morpheus/core/serialisation/mock/serialisers.hpp"
#include "morpheus/core/serialisation/mock/writer.hpp"
#include "morpheus/core/serialisation/read_serialiser.hpp"
#include "morpheus/core/serialisation/write_serialiser.hpp"

#include <catch2/catch_test_macros.hpp>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

namespace morpheus::serialisation
{

using namespace ::testing;
using namespace std::literals::string_view_literals;

TEST_CASE("Verify serialisation of std::chrono::duration", "[morpheus.serialisation.chrono.duration.serialise]")
{
    GIVEN("A std::chrono::duration when outputting to text")
    {
        auto const value = std::chrono::days{7};

        THEN("Expect the following sequence of operations on the underlying writer")
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("7d")))).Times(1);

            WHEN("Serialising the std::expected")
            {
                serialiser.serialise(value);
            }
        }
    }
    GIVEN("An std::chrono::duration when outputting not outputting to text")
    {
        auto const value = std::chrono::days{7};

        THEN("Expect the following sequence of operations on the underlying writer")
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
#if (MORPHEUS_IS_CLANG_COMPILER)
            // See morpheus/core/serialisation/adapters/std/chrono.hpp to see why its std::int64_t here
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::int64_t>(Eq(value.count())))).Times(1);
#else
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::chrono::days::rep>(Eq(value.count())))).Times(1);
#endif // (MORPHEUS_IS_CLANG_COMPILER)

            WHEN("Serialising the std::expected")
            {
                serialiser.serialise(value);
            }
        }
    }
}

TEST_CASE("Verify deserialisation of std::chrono::duration", "[morpheus.serialisation.chrono.duration.deserialise]")
{
    GIVEN("Expected contents of a std::chrono::duration holding a value")
    {
        auto const actualValue = std::chrono::days{7};

        THEN("Expect the following sequence of operations on the underlying writer")
        {
            InSequence const seq;
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("7d"));

            WHEN("Deserialising the std::chrono::duration")
            {
                auto const expected = serialiser.deserialise<std::chrono::days>();
                REQUIRE(expected == actualValue);
            }
        }
    }
    GIVEN("Expected contents of a std::chrono::duration holding an error")
    {
        auto const actualValue = std::chrono::days{7};

        THEN("Expect the following sequence of operations on the underlying writer")
        {
            InSequence const seq;
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::chrono::days::rep>())).WillOnce(Return(actualValue.count()));

            WHEN("Deserialising the std::chrono::duration")
            {
                auto const expected = serialiser.deserialise<std::chrono::days>();
                REQUIRE(expected == actualValue);
            }
        }
    }
}

TEST_CASE("Verify serialisation of std::chrono::time_zone", "[morpheus.serialisation.chrono.time_zone.serialise]")
{
    GIVEN("A std::chrono::time_zone")
    {
        auto const& value = *conf::date::locate_zone("Etc/UTC");

        THEN("Expect the following sequence of operations on the underlying writer")
        {
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq(value.name())))).Times(1);

            WHEN("Serialising the std::chrono::time_zone")
            {
                serialiser.serialise(value);
            }
        }
    }
}

TEST_CASE("Verify deserialisation of std::chrono::time_zone", "[morpheus.serialisation.chrono.time_zone.deserialise]")
{
    GIVEN("Expected contents of a std::chrono::time_zone holding a value")
    {
        auto const& actualValue = *conf::date::locate_zone("Etc/UTC");

        THEN("Expect the following sequence of operations on the underlying writer")
        {
            InSequence const seq;
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("Etc/UTC"));

            WHEN("Deserialising the std::chrono::time_zone")
            {
                auto const expected = serialiser.template deserialise<conf::date::time_zone>();
                REQUIRE(expected.get() == actualValue);
            }
        }
    }
}

TEST_CASE("Verify serialisation of std::chrono date single-field types", "[morpheus.serialisation.chrono.date.serialise]")
{
    using namespace conf::date;

    SECTION("day")
    {
        auto const value = day{8};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("08")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(8)))).Times(1);
            serialiser.serialise(value);
        }
    }

    SECTION("month")
    {
        auto const value = month{10};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("Oct")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(10)))).Times(1);
            serialiser.serialise(value);
        }
    }

    SECTION("year")
    {
        auto const value = year{1980};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("1980")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::int16_t>(Eq(1980)))).Times(1);
            serialiser.serialise(value);
        }
    }

    SECTION("weekday")
    {
        auto const value = weekday{3};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("Wed")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(3)))).Times(1);
            serialiser.serialise(value);
        }
    }

    SECTION("weekday_last")
    {
        auto const value = weekday_last{Monday[last]};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("Mon[last]")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(1)))).Times(1);
            serialiser.serialise(value);
        }
    }

    SECTION("month_day_last")
    {
        auto const value = month_day_last{month{10}};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("Oct/last")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(10)))).Times(1);
            serialiser.serialise(value);
        }
    }
}

TEST_CASE("Verify serialisation of std::chrono date composite types", "[morpheus.serialisation.chrono.date.serialise]")
{
    using namespace conf::date;

    SECTION("weekday_indexed")
    {
        auto const value = weekday_indexed{Wednesday[2]};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("Wed[2]")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("weekday"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(3)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("index"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(2)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), endComposite()).Times(1);
            serialiser.serialise(value);
        }
    }

    SECTION("month_day")
    {
        auto const value = month_day{month{10}, day{8}};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("Oct/08")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(10)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("day"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(8)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), endComposite()).Times(1);
            serialiser.serialise(value);
        }
    }

    SECTION("month_weekday")
    {
        auto const value = month_weekday{month{10}, Wednesday[2]};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("Oct/Wed[2]")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(10)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("weekday"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(3)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("index"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(2)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), endComposite()).Times(1);
            serialiser.serialise(value);
        }
    }

    SECTION("month_weekday_last")
    {
        auto const value = month_weekday_last{month{10}, Monday[last]};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("Oct/Mon[last]")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(10)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("weekday"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(1)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), endComposite()).Times(1);
            serialiser.serialise(value);
        }
    }

    SECTION("year_month")
    {
        auto const value = year_month{year{1980}, month{10}};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("1980/Oct")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("year"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::int16_t>(Eq(1980)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(10)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), endComposite()).Times(1);
            serialiser.serialise(value);
        }
    }

    SECTION("year_month_day")
    {
        auto const value = year_month_day{year{1980}, month{10}, day{8}};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("1980-10-08")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("year"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::int16_t>(Eq(1980)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(10)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("day"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(8)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), endComposite()).Times(1);
            serialiser.serialise(value);
        }
    }

    SECTION("year_month_day_last")
    {
        auto const value = year_month_day_last{year{1980}, month_day_last{month{10}}};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("1980/Oct/last")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("year"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::int16_t>(Eq(1980)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(10)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), endComposite()).Times(1);
            serialiser.serialise(value);
        }
    }

    SECTION("year_month_weekday")
    {
        auto const value = year_month_weekday{year{1980}, month{10}, Wednesday[2]};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("1980/Oct/Wed[2]")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            REQUIRE_THROWS_AS(serialiser.serialise(year_month_weekday{year{2023}, month{2}, Monday[5]}), conf::fmt::format_error);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("year"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::int16_t>(Eq(1980)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(10)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("weekday"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(3)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("index"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(2)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), endComposite()).Times(1);
            serialiser.serialise(value);
        }
    }

    SECTION("year_month_weekday_last")
    {
        auto const value = year_month_weekday_last{year{1980}, month{10}, Monday[last]};
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq("1980/Oct/Mon[last]")))).Times(1);
            serialiser.serialise(value);
        }
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("year"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::int16_t>(Eq(1980)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(10)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginValue("weekday"sv)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::uint8_t>(Eq(1)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endValue()).Times(1);
            EXPECT_CALL(serialiser.writer(), endComposite()).Times(1);
            serialiser.serialise(value);
        }
    }
}

TEST_CASE("Verify deserialisation of std::chrono date single-field types", "[morpheus.serialisation.chrono.date.deserialise]")
{
    using namespace conf::date;

    SECTION("day")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("08"));
            REQUIRE(serialiser.deserialise<day>() == day{8});
        }
        {
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{8}));
            REQUIRE(serialiser.deserialise<day>() == day{8});
        }
    }

    SECTION("month")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("Oct"));
            REQUIRE(serialiser.deserialise<month>() == month{10});
        }
        {
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{10}));
            REQUIRE(serialiser.deserialise<month>() == month{10});
        }
    }

    SECTION("year")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("1980"));
            REQUIRE(serialiser.deserialise<year>() == year{1980});
        }
        {
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::int16_t>())).WillOnce(Return(std::int16_t{1980}));
            REQUIRE(serialiser.deserialise<year>() == year{1980});
        }
    }

    SECTION("weekday")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("Wed"));
            REQUIRE(serialiser.deserialise<weekday>() == weekday{3});
        }
        {
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{3}));
            REQUIRE(serialiser.deserialise<weekday>() == weekday{3});
        }
    }

    SECTION("weekday_last")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("Mon[last]"));
            REQUIRE(serialiser.deserialise<weekday_last>() == weekday_last{Monday[last]});
        }
        {
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{1}));
            REQUIRE(serialiser.deserialise<weekday_last>() == weekday_last{Monday[last]});
        }
    }

    SECTION("month_day_last")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("Oct/last"));
            REQUIRE(serialiser.deserialise<month_day_last>() == month_day_last{month{10}});
        }
        {
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{10}));
            REQUIRE(serialiser.deserialise<month_day_last>() == month_day_last{month{10}});
        }
    }
}

TEST_CASE("Verify deserialisation of std::chrono date composite types", "[morpheus.serialisation.chrono.date.deserialise]")
{
    using namespace conf::date;

    SECTION("weekday_indexed")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("Wed[2]"));
            REQUIRE(serialiser.deserialise<weekday_indexed>() == weekday_indexed{Wednesday[2]});
        }
        {
            InSequence const seq;
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("weekday"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{3}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("index"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{2}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), endComposite()).Times(1);
            REQUIRE(serialiser.deserialise<weekday_indexed>() == weekday_indexed{Wednesday[2]});
        }
    }

    SECTION("month_day")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("Oct/08"));
            REQUIRE(serialiser.deserialise<month_day>() == month_day{month{10}, day{8}});
        }
        {
            InSequence const seq;
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{10}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("day"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{8}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), endComposite()).Times(1);
            REQUIRE(serialiser.deserialise<month_day>() == month_day{month{10}, day{8}});
        }
    }

    SECTION("month_weekday")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("Oct/Wed[2]"));
            REQUIRE(serialiser.deserialise<month_weekday>() == month_weekday{month{10}, Wednesday[2]});
        }
        {
            InSequence const seq;
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{10}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("weekday"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{3}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("index"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{2}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), endComposite()).Times(1);
            REQUIRE(serialiser.deserialise<month_weekday>() == month_weekday{month{10}, Wednesday[2]});
        }
    }

    SECTION("month_weekday_last")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("Oct/Mon[last]"));
            REQUIRE(serialiser.deserialise<month_weekday_last>() == month_weekday_last{month{10}, Monday[last]});
        }
        {
            InSequence const seq;
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{10}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("weekday"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{1}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), endComposite()).Times(1);
            REQUIRE(serialiser.deserialise<month_weekday_last>() == month_weekday_last{month{10}, Monday[last]});
        }
    }

    SECTION("year_month")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("1980/Oct"));
            REQUIRE(serialiser.deserialise<year_month>() == year_month{year{1980}, month{10}});
        }
        {
            InSequence const seq;
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("year"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::int16_t>())).WillOnce(Return(std::int16_t{1980}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{10}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), endComposite()).Times(1);
            REQUIRE(serialiser.deserialise<year_month>() == year_month{year{1980}, month{10}});
        }
    }

    SECTION("year_month_day")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("1980-10-08"));
            REQUIRE(serialiser.deserialise<year_month_day>() == year_month_day{year{1980}, month{10}, day{8}});
        }
        {
            InSequence const seq;
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("year"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::int16_t>())).WillOnce(Return(std::int16_t{1980}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{10}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("day"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{8}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), endComposite()).Times(1);
            REQUIRE(serialiser.deserialise<year_month_day>() == year_month_day{year{1980}, month{10}, day{8}});
        }
    }

    SECTION("year_month_day_last")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("1980/Oct/last"));
            REQUIRE(serialiser.deserialise<year_month_day_last>() == year_month_day_last{year{1980}, month_day_last{month{10}}});
        }
        {
            InSequence const seq;
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("year"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::int16_t>())).WillOnce(Return(std::int16_t{1980}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{10}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), endComposite()).Times(1);
            REQUIRE(serialiser.deserialise<year_month_day_last>() == year_month_day_last{year{1980}, month_day_last{month{10}}});
        }
    }

    SECTION("year_month_weekday")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("1980/Oct/Wed[2]"));
            REQUIRE(serialiser.deserialise<year_month_weekday>() == year_month_weekday{year{1980}, month{10}, Wednesday[2]});
        }
        {
            InSequence const seq;
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("year"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::int16_t>())).WillOnce(Return(std::int16_t{1980}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{10}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("weekday"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{3}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("index"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{2}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), endComposite()).Times(1);
            REQUIRE(serialiser.deserialise<year_month_weekday>() == year_month_weekday{year{1980}, month{10}, Wednesday[2]});
        }
    }

    SECTION("year_month_weekday_last")
    {
        {
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return("1980/Oct/Mon[last]"));
            REQUIRE(serialiser.deserialise<year_month_weekday_last>() == year_month_weekday_last{year{1980}, month{10}, Monday[last]});
        }
        {
            InSequence const seq;
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), beginComposite()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("year"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::int16_t>())).WillOnce(Return(std::int16_t{1980}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("month"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{10}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginValue("weekday"sv)).Times(1);
            EXPECT_CALL(serialiser.reader(), read(An<std::uint8_t>())).WillOnce(Return(std::uint8_t{1}));
            EXPECT_CALL(serialiser.reader(), endValue()).Times(1);
            EXPECT_CALL(serialiser.reader(), endComposite()).Times(1);
            REQUIRE(serialiser.deserialise<year_month_weekday_last>() == year_month_weekday_last{year{1980}, month{10}, Monday[last]});
        }
    }
}

} // namespace morpheus::serialisation
