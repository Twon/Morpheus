#include "morpheus/core/serialisation/adapters/fn/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/mock/reader.hpp"
#include "morpheus/core/serialisation/mock/serialisers.hpp"
#include "morpheus/core/serialisation/mock/writer.hpp"
#include "morpheus/core/serialisation/read_serialiser.hpp"
#include "morpheus/core/serialisation/write_serialiser.hpp"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <fn/optional.hpp>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

namespace morpheus::serialisation
{

using namespace ::testing;

TEMPLATE_TEST_CASE("Verify serialisation of optional-like types",
                   "[morpheus.serialisation.optional.serialise]",
                   std::optional<std::int64_t>,
                   fn::optional<std::int64_t>)
{
    GIVEN("An optional holding a value")
    {
        constexpr std::int64_t actualValue = 10;
        auto const value = TestType(actualValue);

        THEN("Expect the following sequence of operations on the underlying writer")
        {
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), beginNullable(false)).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::int64_t>(Eq(actualValue)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endNullable()).Times(1);

            WHEN("Serialising the optional")
            {
                serialiser.serialise(value);
            }
        }
    }
    GIVEN("An empty optional")
    {
        auto const value = TestType();

        THEN("Expect the following sequence of operations on the underlying writer")
        {
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), beginNullable(true)).Times(1);
            EXPECT_CALL(serialiser.writer(), endNullable()).Times(1);

            WHEN("Serialising the optional")
            {
                serialiser.serialise(value);
            }
        }
    }
}

TEMPLATE_TEST_CASE("Verify deserialisation of optional-like types",
                   "[morpheus.serialisation.optional.deserialise]",
                   std::optional<std::int64_t>,
                   fn::optional<std::int64_t>)
{
    GIVEN("Expected contents of an optional holding a value")
    {
        constexpr std::int64_t actualValue = 10;

        THEN("Expect the following sequence of operations on the underlying writer")
        {
            MockedReadSerialiser<> serialiser;
            EXPECT_CALL(serialiser.reader(), beginNullable()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.reader(), read(An<std::int64_t>())).WillOnce(Return(actualValue));
            EXPECT_CALL(serialiser.reader(), endNullable()).Times(1);

            WHEN("Deserialising the optional")
            {
                auto const optional = serialiser.deserialise<TestType>();
                REQUIRE(optional.has_value());
                REQUIRE(*optional == actualValue);
            }
        }
    }
    GIVEN("Expected contents of an empty optional")
    {
        THEN("Expect the following sequence of operations on the underlying writer")
        {
            MockedReadSerialiser<> serialiser;
            EXPECT_CALL(serialiser.reader(), beginNullable()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.reader(), endNullable()).Times(1);

            WHEN("Deserialising the optional")
            {
                auto const optional = serialiser.deserialise<TestType>();
                REQUIRE(!optional);
            }
        }
    }
}

} // namespace morpheus::serialisation
