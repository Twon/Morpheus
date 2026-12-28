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

} // namespace morpheus::serialisation
