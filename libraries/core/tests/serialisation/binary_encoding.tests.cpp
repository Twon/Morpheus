#include "morpheus/core/serialisation/binary_encoding.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace morpheus::serialisation
{

TEST_CASE("Binary encoding encodes and decodes Base64 and Hex", "[morpheus.serialisation.binary_encoding]")
{
    SECTION("Empty byte span")
    {
        std::span<std::byte const> const empty;
        REQUIRE(encodeBinary(empty, BinaryEncoding::Base64).empty());
        REQUIRE(decodeBinary("", BinaryEncoding::Base64).empty());
        REQUIRE(encodeBinary(empty, BinaryEncoding::Hex).empty());
        REQUIRE(decodeBinary("", BinaryEncoding::Hex).empty());
    }

    SECTION("Base64 roundtrip across padding lengths")
    {
        std::vector<std::byte> const one{std::byte{0x41}};
        std::vector<std::byte> const two{std::byte{0x41}, std::byte{0x42}};
        std::vector<std::byte> const three{std::byte{10}, std::byte{20}, std::byte{30}};

        REQUIRE(encodeBinary(one, BinaryEncoding::Base64) == "QQ==");
        REQUIRE(decodeBinary("QQ==", BinaryEncoding::Base64) == one);
        REQUIRE(decodeBinary("QQ", BinaryEncoding::Base64) == one);

        REQUIRE(encodeBinary(two, BinaryEncoding::Base64) == "QUI=");
        REQUIRE(decodeBinary("QUI=", BinaryEncoding::Base64) == two);

        REQUIRE(encodeBinary(three, BinaryEncoding::Base64) == "ChQe");
        REQUIRE(decodeBinary("ChQe", BinaryEncoding::Base64) == three);
    }

    SECTION("Hex roundtrip and case-insensitive decoding")
    {
        std::vector<std::byte> const data{
            std::byte{0x00}, std::byte{0x09}, std::byte{0x0A}, std::byte{0x14}, std::byte{0x9F}, std::byte{0xFE}, std::byte{0xFF}};
        REQUIRE(encodeBinary(data, BinaryEncoding::Hex) == "00090A149FFEFF");
        REQUIRE(decodeBinary("00090A149FFEFF", BinaryEncoding::Hex) == data);
        REQUIRE(decodeBinary("00090a149ffeff", BinaryEncoding::Hex) == data);
    }

    SECTION("Invalid inputs throw std::invalid_argument")
    {
        REQUIRE_THROWS_AS(decodeBinary("!!!", BinaryEncoding::Base64), std::invalid_argument);
        REQUIRE_THROWS_AS(decodeBinary("A", BinaryEncoding::Base64), std::invalid_argument);
        REQUIRE_THROWS_AS(decodeBinary("=", BinaryEncoding::Base64), std::invalid_argument);
        REQUIRE_THROWS_AS(decodeBinary("==", BinaryEncoding::Base64), std::invalid_argument);
        REQUIRE_THROWS_AS(decodeBinary("QQ=", BinaryEncoding::Base64), std::invalid_argument);
        REQUIRE_THROWS_AS(decodeBinary("AAAA=", BinaryEncoding::Base64), std::invalid_argument);
        REQUIRE_THROWS_AS(decodeBinary("QQ=A", BinaryEncoding::Base64), std::invalid_argument);
        REQUIRE_THROWS_AS(decodeBinary("QQ===", BinaryEncoding::Base64), std::invalid_argument);

        REQUIRE_THROWS_AS(decodeBinary("0", BinaryEncoding::Hex), std::invalid_argument);
        REQUIRE_THROWS_AS(decodeBinary("0G", BinaryEncoding::Hex), std::invalid_argument);
        REQUIRE_THROWS_AS(decodeBinary("ZZ", BinaryEncoding::Hex), std::invalid_argument);

        auto const invalidEncoding = static_cast<BinaryEncoding>(255);
        std::vector<std::byte> const sample{std::byte{0x01}};
        REQUIRE_THROWS_AS(encodeBinary(sample, invalidEncoding), std::invalid_argument);
        REQUIRE_THROWS_AS(decodeBinary("01", invalidEncoding), std::invalid_argument);
    }
}

TEST_CASE("JsonWriter and JsonReader support configurable BinaryEncoding", "[morpheus.serialisation.binary_encoding.json]")
{
    std::vector<std::byte> const data{std::byte{0x0A}, std::byte{0x14}, std::byte{0x1E}};

    SECTION("Hex encoding in JSON")
    {
        std::ostringstream oss;
        JsonWriteSerialiser writer{std::in_place, oss, BinaryEncoding::Hex};
        REQUIRE(writer.writer().binaryEncoding() == BinaryEncoding::Hex);
        writer.serialise(data);
        REQUIRE(oss.str() == R"("0A141E")");

        std::istringstream iss(oss.str());
        JsonReadSerialiser reader{std::in_place, iss, true, BinaryEncoding::Hex};
        REQUIRE(reader.reader().binaryEncoding() == BinaryEncoding::Hex);
        REQUIRE(reader.deserialise<std::vector<std::byte>>() == data);
    }

    SECTION("Invalid hex in JsonReader throws JsonException")
    {
        std::istringstream iss(R"("0G")");
        JsonReadSerialiser reader{std::in_place, iss, false, BinaryEncoding::Hex};
        REQUIRE_THROWS_AS(reader.deserialise<std::vector<std::byte>>(), JsonException);
    }

    SECTION("Empty byte span in JSON")
    {
        std::vector<std::byte> const empty;
        for (auto const enc : {BinaryEncoding::Base64, BinaryEncoding::Hex})
        {
            std::ostringstream oss;
            JsonWriteSerialiser writer{std::in_place, oss, enc};
            writer.serialise(empty);
            REQUIRE(oss.str() == R"("")");

            std::istringstream iss(oss.str());
            JsonReadSerialiser reader{std::in_place, iss, true, enc};
            REQUIRE(reader.deserialise<std::vector<std::byte>>().empty());
        }
    }
}

} // namespace morpheus::serialisation
