#include "morpheus/core/serialisation/adapters/boost/uuid.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"
#include "morpheus/core/serialisation/mock/reader.hpp"
#include "morpheus/core/serialisation/mock/serialisers.hpp"
#include "morpheus/core/serialisation/mock/writer.hpp"
#include "morpheus/core/serialisation/read_serialiser.hpp"
#include "morpheus/core/serialisation/write_serialiser.hpp"

#include <boost/uuid/uuid.hpp>
#include <catch2/catch_test_macros.hpp>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace morpheus::serialisation
{

using ::testing::An;
using ::testing::ElementsAreArray;
using ::testing::Eq;
using ::testing::InSequence;
using ::testing::Matcher;
using ::testing::Return;
using namespace std::literals::string_view_literals;

namespace
{

constexpr boost::uuids::uuid sampleUuid{
    {0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10}
};

constexpr std::string_view sampleUuidString = "01234567-89ab-cdef-fedc-ba9876543210"sv;
constexpr std::string_view nilUuidString = "00000000-0000-0000-0000-000000000000"sv;

constexpr std::array<std::byte, 16> sampleUuidBytes = {
    std::byte{0x01},
    std::byte{0x23},
    std::byte{0x45},
    std::byte{0x67},
    std::byte{0x89},
    std::byte{0xab},
    std::byte{0xcd},
    std::byte{0xef},
    std::byte{0xfe},
    std::byte{0xdc},
    std::byte{0xba},
    std::byte{0x98},
    std::byte{0x76},
    std::byte{0x54},
    std::byte{0x32},
    std::byte{0x10},
};

} // namespace

TEST_CASE("Verify serialisation of boost::uuids::uuid", "[morpheus.serialisation.boost.uuid.serialise]")
{
    GIVEN("A non-nil boost::uuids::uuid with a textual writer")
    {
        THEN("Expect the UUID to be written as its canonical string representation")
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq(sampleUuidString)))).Times(1);

            WHEN("Serialising the boost::uuids::uuid")
            {
                serialiser.serialise(sampleUuid);
            }
        }
    }
    GIVEN("A nil boost::uuids::uuid with a textual writer")
    {
        boost::uuids::uuid const nilUuid{};

        THEN("Expect the nil UUID to be written as all zeroes")
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(true));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::string_view>(Eq(nilUuidString)))).Times(1);

            WHEN("Serialising the nil boost::uuids::uuid")
            {
                serialiser.serialise(nilUuid);
            }
        }
    }
    GIVEN("A non-nil boost::uuids::uuid with a non-textual writer")
    {
        THEN("Expect the raw 16 bytes to be written to the underlying writer")
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), isTextual()).WillOnce(Return(false));
            EXPECT_CALL(serialiser.writer(), write(Matcher<std::span<std::byte const>>(ElementsAreArray(sampleUuidBytes)))).Times(1);

            WHEN("Serialising the boost::uuids::uuid")
            {
                serialiser.serialise(sampleUuid);
            }
        }
    }
}

TEST_CASE("Verify deserialisation of boost::uuids::uuid", "[morpheus.serialisation.boost.uuid.deserialise]")
{
    GIVEN("A valid UUID string with a textual reader")
    {
        THEN("Expect the UUID to be read from the string representation")
        {
            InSequence const seq;
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return(std::string{sampleUuidString}));

            WHEN("Deserialising the boost::uuids::uuid")
            {
                auto const uuid = serialiser.deserialise<boost::uuids::uuid>();
                REQUIRE(uuid == sampleUuid);
            }
        }
    }
    GIVEN("A nil UUID string with a textual reader")
    {
        THEN("Expect a nil UUID to be deserialised")
        {
            InSequence const seq;
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return(std::string{nilUuidString}));

            WHEN("Deserialising the boost::uuids::uuid")
            {
                auto const uuid = serialiser.deserialise<boost::uuids::uuid>();
                REQUIRE(uuid.is_nil());
            }
        }
    }
    GIVEN("An invalid UUID string with a textual reader")
    {
        THEN("Expect a runtime_error to be thrown")
        {
            InSequence const seq;
            MockedReadSerialiser<true> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::string>())).WillOnce(Return(std::string{"not-a-valid-uuid"}));

            WHEN("Deserialising the boost::uuids::uuid")
            {
                REQUIRE_THROWS_AS(serialiser.deserialise<boost::uuids::uuid>(), std::runtime_error);
            }
        }
    }
    GIVEN("Valid 16-byte binary data with a non-textual reader")
    {
        std::vector<std::byte> const bytes(sampleUuidBytes.begin(), sampleUuidBytes.end());

        THEN("Expect the raw 16 bytes to be deserialised into the UUID")
        {
            InSequence const seq;
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::vector<std::byte>>())).WillOnce(Return(bytes));

            WHEN("Deserialising the boost::uuids::uuid")
            {
                auto const uuid = serialiser.deserialise<boost::uuids::uuid>();
                REQUIRE(uuid == sampleUuid);
            }
        }
    }
    GIVEN("Invalid binary byte count with a non-textual reader")
    {
        std::vector<std::byte> const invalidBytes = {std::byte{0x01}, std::byte{0x02}, std::byte{0x03}};

        THEN("Expect a BinaryException to be thrown")
        {
            InSequence const seq;
            MockedReadSerialiser<false> serialiser;
            EXPECT_CALL(serialiser.reader(), read(An<std::vector<std::byte>>())).WillOnce(Return(invalidBytes));

            WHEN("Deserialising the boost::uuids::uuid")
            {
                REQUIRE_THROWS_AS(serialiser.deserialise<boost::uuids::uuid>(), BinaryException);
            }
        }
    }
}

} // namespace morpheus::serialisation
