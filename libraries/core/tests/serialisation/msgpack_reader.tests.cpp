#include "morpheus/core/serialisation/adapters/boost/dynamic_bitset.hpp"
#include "morpheus/core/serialisation/adapters/std/array.hpp"
#include "morpheus/core/serialisation/adapters/std/bitset.hpp"
#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/tuple.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"
#include "morpheus/core/serialisation/msgpack_reader.hpp"
#include "morpheus/core/serialisation/msgpack_writer.hpp"
#include "morpheus/core/serialisation/read_serialiser.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"

#include <boost/dynamic_bitset/dynamic_bitset.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace morpheus::serialisation
{

namespace
{

[[nodiscard]] std::string fromBytes(std::vector<std::uint8_t> const& bytes)
{
    std::string out;
    for (std::uint8_t const b : bytes)
        out.push_back(static_cast<char>(b));
    return out;
}

} // namespace

TEST_CASE("MsgPackReader reports non-textual format and supports move semantics", "[morpheus.serialisation.msgpack.reader]")
{
    STATIC_REQUIRE(!MsgPackReader::isTextual());

    std::istringstream iss{fromBytes({0xC3U, 0xC2U})};
    MsgPackReader r1{iss};
    MsgPackReader r2{std::move(r1)};
    REQUIRE(r2.read<bool>() == true);

    std::istringstream iss2{fromBytes({0x07U, 0xCCU, 0xABU})};
    MsgPackReader r3{iss2};
    r2 = std::move(r3);
    REQUIRE(r2.read<std::uint8_t>() == 7U);
    REQUIRE(r2.read<std::byte>() == std::byte{0xAB});
}

TEST_CASE("MsgPackReader reads all integer encodings and validates ranges", "[morpheus.serialisation.msgpack.reader]")
{
    // All 10 MessagePack integer encodings
    std::istringstream iss{fromBytes({
        0x2AU,                                                         // pos fixint 42
        0xFFU,                                                         // neg fixint -1
        0xCCU, 0xC8U,                                                  // uint8 200
        0xCDU, 0x01U, 0x2CU,                                           // uint16 300
        0xCEU, 0x00U, 0x01U, 0x00U, 0x00U,                             // uint32 65536
        0xCFU, 0x00U, 0x00U, 0x00U, 0x01U, 0x00U, 0x00U, 0x00U, 0x00U, // uint64 4294967296
        0xD0U, 0xCEU,                                                  // int8 -50
        0xD1U, 0xFEU, 0x0CU,                                           // int16 -500
        0xD2U, 0xFFU, 0xFEU, 0x79U, 0x60U,                             // int32 -100000
        0xD3U, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0x00U, 0x00U, 0x00U, 0x00U, // int64 -4294967296
    })};
    MsgPackReader reader{iss};
    REQUIRE(reader.read<std::uint8_t>() == 42U);
    REQUIRE(reader.read<std::int8_t>() == -1);
    REQUIRE(reader.read<std::uint8_t>() == 200U);
    REQUIRE(reader.read<std::uint16_t>() == 300U);
    REQUIRE(reader.read<std::uint32_t>() == 65536U);
    REQUIRE(reader.read<std::uint64_t>() == 4294967296ULL);
    REQUIRE(reader.read<std::int8_t>() == -50);
    REQUIRE(reader.read<std::int16_t>() == -500);
    REQUIRE(reader.read<std::int32_t>() == -100000);
    REQUIRE(reader.read<std::int64_t>() == -4294967296LL);

    // Exact fixint boundaries (0x7F = 127, 0xE0 = -32) for integer reads
    {
        std::istringstream boundaryIss{fromBytes({0x7FU, 0xE0U})};
        MsgPackReader r{boundaryIss};
        REQUIRE(r.read<std::uint64_t>() == 127ULL);
        REQUIRE(r.read<std::int64_t>() == -32LL);
    }

    // Out-of-range checks
    {
        std::istringstream negForUnsigned{fromBytes({0xFFU})};
        MsgPackReader r{negForUnsigned};
        REQUIRE_THROWS_AS(r.read<std::uint32_t>(), MsgPackException);
    }
    {
        std::istringstream tooBigForInt8{fromBytes({0xCCU, 0x80U})};
        MsgPackReader r{tooBigForInt8};
        REQUIRE_THROWS_AS(r.read<std::int8_t>(), MsgPackException);
    }
    {
        std::istringstream tooSmallForInt8{fromBytes({0xD1U, 0xFFU, 0x7FU})}; // -129
        MsgPackReader r{tooSmallForInt8};
        REQUIRE_THROWS_AS(r.read<std::int8_t>(), MsgPackException);
    }
    {
        std::istringstream u64MaxForI64{fromBytes({0xCFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU})};
        MsgPackReader r{u64MaxForI64};
        REQUIRE_THROWS_AS(r.read<std::int64_t>(), MsgPackException);
    }
}

TEST_CASE("MsgPackReader reads floats, doubles, and cross-numeric conversions", "[morpheus.serialisation.msgpack.reader]")
{
    std::ostringstream oss;
    MsgPackWriter writer{oss};
    writer.write(1.5F);
    writer.write(2.25);
    writer.write(std::numeric_limits<double>::quiet_NaN());
    writer.write(std::numeric_limits<double>::infinity());
    writer.write(-std::numeric_limits<double>::infinity());
    writer.write(std::int32_t{-12});
    writer.write(std::uint32_t{34});
    writer.write(std::int32_t{-56});
    writer.write(std::uint32_t{78});
    writer.write(3.5F);
    writer.write(1e300); // overflows float

    std::istringstream iss{oss.str()};
    MsgPackReader reader{iss};
    REQUIRE(reader.read<float>() == 1.5F);
    REQUIRE(reader.read<float>() == 2.25F);
    REQUIRE(std::isnan(reader.read<float>()));
    auto const posInf = reader.read<float>();
    REQUIRE(std::isinf(posInf));
    REQUIRE(!std::signbit(posInf));
    auto const negInf = reader.read<float>();
    REQUIRE(std::isinf(negInf));
    REQUIRE(std::signbit(negInf));
    REQUIRE(reader.read<float>() == -12.0F);
    REQUIRE(reader.read<float>() == 34.0F);
    REQUIRE(reader.read<double>() == -56.0);
    REQUIRE(reader.read<double>() == 78.0);
    REQUIRE(reader.read<double>() == 3.5);
    REQUIRE_THROWS_AS(reader.read<float>(), MsgPackException);

    // Exact isIntegerTag boundaries (0x7F, 0xE0, 0xCC uint8, 0xD3 int64) via float and double reads
    {
        std::istringstream issBounds{fromBytes({
            0x7FU,                                                         // pos fixint max (127)
            0xE0U,                                                         // neg fixint min (-32)
            0xCCU, 0xC8U,                                                  // kTagUint8 (200)
            0xD3U, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0x00U, 0x00U, 0x00U, 0x00U, // kTagInt64 (-4294967296)
            0x7FU,                                                         // pos fixint max (127)
            0xE0U,                                                         // neg fixint min (-32)
            0xCCU, 0xC8U,                                                  // kTagUint8 (200)
            0xD3U, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0x00U, 0x00U, 0x00U, 0x00U, // kTagInt64 (-4294967296)
        })};
        MsgPackReader r{issBounds};
        REQUIRE(r.read<double>() == 127.0);
        REQUIRE(r.read<double>() == -32.0);
        REQUIRE(r.read<double>() == 200.0);
        REQUIRE(r.read<double>() == -4294967296.0);
        REQUIRE(r.read<float>() == 127.0F);
        REQUIRE(r.read<float>() == -32.0F);
        REQUIRE(r.read<float>() == 200.0F);
        REQUIRE(r.read<float>() == -4294967296.0F);
    }
}

TEST_CASE("MsgPackReader reads strings, binary, arrays, and maps across all size tiers", "[morpheus.serialisation.msgpack.reader]")
{
    // Multi-chunk (> 64 KiB) str32 and bin32
    std::string const largeStr(70000, 'Z');
    std::vector<std::byte> const largeBin(70000, std::byte{0x5A});
    std::string const medStr(300, 'M');
    std::string const smallStr(40, 'S');
    std::vector<std::byte> const medBin(300, std::byte{0x3C});

    std::ostringstream oss;
    MsgPackWriter writer{oss};
    writer.write(smallStr);
    writer.write(medStr);
    writer.write(largeStr);
    writer.write(std::span<std::byte const>{medBin});
    writer.write(std::span<std::byte const>{largeBin});

    std::istringstream iss{oss.str()};
    MsgPackReader reader{iss};
    REQUIRE(reader.read<std::string>() == smallStr);
    REQUIRE(reader.read<std::string>() == medStr);
    REQUIRE(reader.read<std::string>() == largeStr);
    REQUIRE(reader.read<std::vector<std::byte>>() == medBin);
    REQUIRE(reader.read<std::vector<std::byte>>() == largeBin);

    // array16, array32, map16, map32 headers
    {
        std::istringstream arrIss{fromBytes({0xDCU, 0x00U, 0x01U, 0x05U, 0xDDU, 0x00U, 0x00U, 0x00U, 0x01U, 0x06U})};
        MsgPackReader r{arrIss};
        REQUIRE(r.beginSequence() == std::optional<std::size_t>{1});
        REQUIRE(r.read<std::uint8_t>() == 5U);
        r.endSequence();
        REQUIRE(r.beginSequence() == std::optional<std::size_t>{1});
        REQUIRE(r.read<std::uint8_t>() == 6U);
        r.endSequence();
    }
    {
        std::istringstream mapIss{fromBytes({
            0xDEU,
            0x00U,
            0x01U,
            0xA1U,
            'a',
            0x01U,
            0xDFU,
            0x00U,
            0x00U,
            0x00U,
            0x01U,
            0xA1U,
            'b',
            0x02U,
        })};
        MsgPackReader r{mapIss};
        r.beginComposite();
        r.beginValue("a");
        REQUIRE(r.read<std::uint8_t>() == 1U);
        r.endValue();
        r.endComposite();

        r.beginComposite();
        r.beginValue("b");
        REQUIRE(r.read<std::uint8_t>() == 2U);
        r.endValue();
        r.endComposite();
    }
}

TEST_CASE("MsgPackReader handles errors, truncation, wrong tags, and unwinding", "[morpheus.serialisation.msgpack.reader.errors]")
{
    SECTION("EOF on empty stream")
    {
        std::istringstream empty;
        MsgPackReader r{empty};
        REQUIRE_THROWS_AS(r.beginNullable(), MsgPackException);
        REQUIRE_THROWS_AS(r.read<bool>(), MsgPackException);
        REQUIRE_THROWS_AS(r.read<std::int32_t>(), MsgPackException);
        REQUIRE_THROWS_AS(r.read<float>(), MsgPackException);
        REQUIRE_THROWS_AS(r.read<double>(), MsgPackException);
        REQUIRE_THROWS_AS(r.read<std::string>(), MsgPackException);
        REQUIRE_THROWS_AS(r.read<std::vector<std::byte>>(), MsgPackException);
        REQUIRE_THROWS_AS(r.beginComposite(), MsgPackException);
        REQUIRE_THROWS_AS(r.beginSequence(), MsgPackException);
    }

    SECTION("Truncated multi-byte integers and huge declared str32 length without OOM")
    {
        std::istringstream truncInt{fromBytes({0xCDU, 0x01U})};
        MsgPackReader r1{truncInt};
        REQUIRE_THROWS_AS(r1.read<std::uint16_t>(), MsgPackException);

        std::istringstream hugeStr{fromBytes({0xDBU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 'a', 'b'})};
        MsgPackReader r2{hugeStr};
        REQUIRE_THROWS_AS(r2.read<std::string>(), MsgPackException);

        std::istringstream hugeBin{fromBytes({0xC6U, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0x01U})};
        MsgPackReader r3{hugeBin};
        REQUIRE_THROWS_AS(r3.read<std::vector<std::byte>>(), MsgPackException);
    }

    SECTION("Wrong type tags")
    {
        auto checkTag = [](std::uint8_t tag, auto&& fn)
        {
            std::istringstream iss{fromBytes({tag})};
            MsgPackReader r{iss};
            REQUIRE_THROWS_AS(fn(r), MsgPackException);
        };

        checkTag(0x01U, [](MsgPackReader& r) { (void)r.read<bool>(); });
        checkTag(0xC0U, [](MsgPackReader& r) { (void)r.read<std::int32_t>(); });
        checkTag(0xC0U, [](MsgPackReader& r) { (void)r.read<float>(); });
        checkTag(0xC0U, [](MsgPackReader& r) { (void)r.read<double>(); });
        checkTag(0xC0U, [](MsgPackReader& r) { (void)r.read<std::string>(); });
        checkTag(0xC0U, [](MsgPackReader& r) { (void)r.read<std::vector<std::byte>>(); });
        checkTag(0xC0U, [](MsgPackReader& r) { r.beginComposite(); });
        checkTag(0xC0U, [](MsgPackReader& r) { (void)r.beginSequence(); });
    }

    SECTION("Invalid nullable extension tag")
    {
        std::istringstream badType{fromBytes({0xD4U, 0x02U, 0x01U})};
        MsgPackReader r1{badType};
        REQUIRE_THROWS_AS(r1.beginNullable(), MsgPackException);

        std::istringstream zeroDepth{fromBytes({0xD4U, 0x01U, 0x00U})};
        MsgPackReader r2{zeroDepth};
        REQUIRE_THROWS_AS(r2.beginNullable(), MsgPackException);
    }

    SECTION("Composite, value, and sequence structural mismatches")
    {
        std::istringstream iss{fromBytes({0x81U, 0xA1U, 'a', 0x01U})};
        MsgPackReader r{iss};
        REQUIRE_THROWS_AS(r.beginValue("a"), MsgPackException);
        REQUIRE_THROWS_AS(r.endComposite(), MsgPackException);
        REQUIRE_THROWS_AS(r.endSequence(), MsgPackException);

        r.beginComposite();
        REQUIRE_THROWS_AS(r.endSequence(), MsgPackException);
        REQUIRE_THROWS_AS(r.endComposite(), MsgPackException); // 1 unread entry remaining
    }

    SECTION("Key mismatch and exhausted map entries")
    {
        std::istringstream iss{fromBytes({0x81U, 0xA1U, 'a', 0x01U})};
        MsgPackReader r{iss};
        r.beginComposite();
        REQUIRE_THROWS_AS(r.beginValue("b"), MsgPackException);
        // Entry was consumed; next beginValue sees remaining == 0
        REQUIRE_THROWS_AS(r.beginValue("c"), MsgPackException);
    }

    SECTION("readElements without size throws MsgPackException")
    {
        std::istringstream iss{fromBytes({0x90U})};
        MsgPackReader r{iss};
        auto gen = r.readElements<int>([] { return 0; }, std::nullopt);
        REQUIRE_THROWS_AS(gen.begin(), MsgPackException);
    }

    SECTION("Exception unwinding in endComposite and endSequence does not terminate")
    {
        struct UnwindGuard
        {
            MsgPackReader& reader;
            bool isComposite;
            ~UnwindGuard()
            {
                if (isComposite)
                    reader.endComposite();
                else
                    reader.endSequence();
            }
        };

        // Unwinding endComposite() pops matching Composite frame
        std::istringstream compIss{fromBytes({0x81U, 0xA1U, 'a', 0xC0U})};
        MsgPackReader r1{compIss};
        REQUIRE_THROWS_AS((
                              [&]
                              {
                                  auto const scope = makeScopedComposite(r1);
                                  r1.beginValue("a");
                                  (void)r1.read<std::int32_t>();
                              }()),
                          MsgPackException);
        REQUIRE_THROWS_AS(r1.endComposite(), MsgPackException);

        // Unwinding endComposite() does NOT pop a Sequence frame
        std::istringstream seqUnderCompIss{fromBytes({0x90U})};
        MsgPackReader r1b{seqUnderCompIss};
        REQUIRE_THROWS_AS((
                              [&]
                              {
                                  (void)r1b.beginSequence();
                                  UnwindGuard guard{r1b, true};
                                  throw MsgPackException("boom");
                              }()),
                          MsgPackException);
        REQUIRE_NOTHROW(r1b.endSequence());

        // Unwinding endSequence() pops matching Sequence frame
        std::istringstream seqIss{fromBytes({0x91U, 0xC0U})};
        MsgPackReader r2{seqIss};
        REQUIRE_THROWS_AS((
                              [&]
                              {
                                  auto const scope = makeScopedSequence(r2);
                                  (void)r2.read<std::int32_t>();
                              }()),
                          MsgPackException);
        REQUIRE_THROWS_AS(r2.endSequence(), MsgPackException);

        // Unwinding endSequence() does NOT pop a Composite frame
        std::istringstream compUnderSeqIss{fromBytes({0x80U})};
        MsgPackReader r2b{compUnderSeqIss};
        REQUIRE_THROWS_AS((
                              [&]
                              {
                                  r2b.beginComposite();
                                  UnwindGuard guard{r2b, false};
                                  throw MsgPackException("boom");
                              }()),
                          MsgPackException);
        REQUIRE_NOTHROW(r2b.endComposite());
    }

    SECTION("Sequence boundaries, pending nullables, float range, character types, and bitsets")
    {
        using Catch::Matchers::ContainsSubstring;

        // Mismatched nested array length [[1, 2, 3], 4] into tuple<array<int, 2>, int> must fail
        {
            std::istringstream iss{fromBytes({0x92U, 0x93U, 0x01U, 0x02U, 0x03U, 0x04U})};
            MsgPackReadSerialiser serialiser{std::in_place, iss};
            REQUIRE_THROWS_WITH((serialiser.deserialise<std::tuple<std::array<int, 2>, int>>()), ContainsSubstring("unread array elements"));
        }

        // Reading past declared array length must fail
        {
            std::istringstream iss{fromBytes({0x91U, 0x01U})};
            MsgPackReader r{iss};
            REQUIRE(r.beginSequence() == 1U);
            REQUIRE(r.read<int>() == 1);
            REQUIRE_THROWS_WITH(r.read<int>(), ContainsSubstring("past the end"));
        }

        // Pending nested nullable depth must not leak into non-nullable scalar/container reads
        {
            std::istringstream iss{fromBytes({0x92U, 0xD4U, 0x01U, 0x01U, 0x07U})};
            MsgPackReadSerialiser serialiser{std::in_place, iss};
            REQUIRE_THROWS_WITH(serialiser.deserialise<std::vector<std::optional<int>>>(), ContainsSubstring("Expected nested nullable"));
        }

        // Double -> float range boundaries (both lowest and max succeed; outside fails)
        {
            auto encodeDouble = [](double const v)
            {
                std::ostringstream oss{std::ios::binary};
                MsgPackWriter w{oss};
                w.write(v);
                return oss.str();
            };

            std::istringstream maxOk{encodeDouble(static_cast<double>(std::numeric_limits<float>::max()))};
            REQUIRE(MsgPackReader{maxOk}.read<float>() == std::numeric_limits<float>::max());

            std::istringstream lowOk{encodeDouble(static_cast<double>(std::numeric_limits<float>::lowest()))};
            REQUIRE(MsgPackReader{lowOk}.read<float>() == std::numeric_limits<float>::lowest());

            std::istringstream highBad{encodeDouble(1e300)};
            REQUIRE_THROWS_WITH(MsgPackReader{highBad}.read<float>(), ContainsSubstring("overflows float"));

            std::istringstream lowBad{encodeDouble(-1e300)};
            REQUIRE_THROWS_WITH(MsgPackReader{lowBad}.read<float>(), ContainsSubstring("overflows float"));
        }

        // Character types in read<Integer>() (std::in_range compatibility)
        {
            std::istringstream iss{fromBytes({0x41U, 0x42U, 0x43U, 0x44U, 0x45U})};
            MsgPackReader r{iss};
            REQUIRE(r.read<char>() == 'A');
            REQUIRE(r.read<char8_t>() == u8'B');
            REQUIRE(r.read<char16_t>() == u'C');
            REQUIRE(r.read<char32_t>() == U'D');
            REQUIRE(r.read<wchar_t>() == L'E');

            std::istringstream badChar{fromBytes({0xCDU, 0x01U, 0x00U})}; // 256
            REQUIRE_THROWS_AS(MsgPackReader{badChar}.read<char>(), MsgPackException);
        }

        // std::bitset<128> and boost::dynamic_bitset roundtrip with exact MsgPack array counts
        {
            std::bitset<128> largeBits;
            largeBits.set(0);
            largeBits.set(63);
            largeBits.set(64);
            largeBits.set(127);

            std::ostringstream oss{std::ios::binary};
            MsgPackWriteSerialiser ws{std::in_place, oss};
            ws.serialise(largeBits);

            std::istringstream iss{oss.str(), std::ios::binary};
            MsgPackReadSerialiser rs{std::in_place, iss};
            REQUIRE(rs.deserialise<std::bitset<128>>() == largeBits);
        }
        {
            boost::dynamic_bitset<std::uint64_t> dynBits(std::string("1101"));
            std::ostringstream oss{std::ios::binary};
            MsgPackWriteSerialiser ws{std::in_place, oss};
            ws.serialise(dynBits);

            std::istringstream iss{oss.str(), std::ios::binary};
            MsgPackReadSerialiser rs{std::in_place, iss};
            REQUIRE(rs.deserialise<boost::dynamic_bitset<std::uint64_t>>() == dynBits);

            // Corrupted dynamic_bitset with mismatched bit count vs array size throws
            std::istringstream badDyn{fromBytes({0x92U, 0x7FU, 0x01U})}; // 2 elements but 127 bits needs 3 elements
            MsgPackReadSerialiser badRs{std::in_place, badDyn};
            REQUIRE_THROWS_AS(badRs.deserialise<boost::dynamic_bitset<std::uint64_t>>(), std::runtime_error);
        }
    }
}

} // namespace morpheus::serialisation
