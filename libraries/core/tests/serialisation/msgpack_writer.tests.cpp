#include "morpheus/core/serialisation/exceptions.hpp"
#include "morpheus/core/serialisation/msgpack_writer.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ostream>
#include <sstream>
#include <streambuf>
#include <string>
#include <vector>

namespace morpheus::serialisation
{

namespace
{

class FailingStreamBuf : public std::streambuf
{
protected:
    std::streamsize xsputn(char const*, std::streamsize) override { return 0; }
};

[[nodiscard]] std::vector<std::uint8_t> toBytes(std::ostringstream const& oss)
{
    auto const str = oss.str();
    std::vector<std::uint8_t> out;
    for (char const c : str)
        out.push_back(static_cast<std::uint8_t>(c));
    return out;
}

template <typename Fn>
[[nodiscard]] std::vector<std::uint8_t> encodeBytes(Fn&& fn)
{
    std::ostringstream oss;
    MsgPackWriter writer{oss};
    fn(writer);
    return toBytes(oss);
}

} // namespace

TEST_CASE("MsgPackWriter reports non-textual format", "[morpheus.serialisation.msgpack.writer]")
{
    STATIC_REQUIRE(!MsgPackWriter::isTextual());
}

TEST_CASE("MsgPackWriter encodes booleans, bytes, and nil", "[morpheus.serialisation.msgpack.writer]")
{
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(false); }) == std::vector<std::uint8_t>{0xC2U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(true); }) == std::vector<std::uint8_t>{0xC3U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::byte{0x00}); }) == std::vector<std::uint8_t>{0x00U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::byte{0x7F}); }) == std::vector<std::uint8_t>{0x7FU});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::byte{0x80}); }) == std::vector<std::uint8_t>{0xCCU, 0x80U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::byte{0xFF}); }) == std::vector<std::uint8_t>{0xCCU, 0xFFU});

    REQUIRE(encodeBytes(
                [](MsgPackWriter& w)
                {
                    w.beginNullable(true);
                    w.endNullable();
                }) == std::vector<std::uint8_t>{0xC0U});

    REQUIRE(encodeBytes(
                [](MsgPackWriter& w)
                {
                    w.beginNullable(false);
                    w.beginNullable(true);
                    w.endNullable();
                    w.endNullable();
                }) == std::vector<std::uint8_t>{0xD4U, 0x01U, 0x01U});

    REQUIRE(encodeBytes(
                [](MsgPackWriter& w)
                {
                    w.beginNullable(false);
                    w.beginNullable(false);
                    w.beginNullable(true);
                    w.endNullable();
                    w.endNullable();
                    w.endNullable();
                }) == std::vector<std::uint8_t>{0xD4U, 0x01U, 0x02U});
}

TEST_CASE("MsgPackWriter encodes all unsigned and signed integer ranges canonically", "[morpheus.serialisation.msgpack.writer]")
{
    // Positive fixint (0..127)
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::uint8_t{0}); }) == std::vector<std::uint8_t>{0x00U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::uint8_t{127}); }) == std::vector<std::uint8_t>{0x7FU});

    // uint 8 (128..255)
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::uint8_t{128}); }) == std::vector<std::uint8_t>{0xCCU, 0x80U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::uint8_t{255}); }) == std::vector<std::uint8_t>{0xCCU, 0xFFU});

    // uint 16 (256..65535)
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::uint16_t{256}); }) == std::vector<std::uint8_t>{0xCDU, 0x01U, 0x00U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::uint16_t{65535}); }) == std::vector<std::uint8_t>{0xCDU, 0xFFU, 0xFFU});

    // uint 32 (65536..UINT32_MAX)
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::uint32_t{65536}); }) == std::vector<std::uint8_t>{0xCEU, 0x00U, 0x01U, 0x00U, 0x00U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::numeric_limits<std::uint32_t>::max()); }) ==
            std::vector<std::uint8_t>{0xCEU, 0xFFU, 0xFFU, 0xFFU, 0xFFU});

    // uint 64 (UINT32_MAX+1..UINT64_MAX)
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::uint64_t{0x100000000ULL}); }) ==
            std::vector<std::uint8_t>{0xCFU, 0x00U, 0x00U, 0x00U, 0x01U, 0x00U, 0x00U, 0x00U, 0x00U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::numeric_limits<std::uint64_t>::max()); }) ==
            std::vector<std::uint8_t>{0xCFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU});

    // Signed non-negative
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::int8_t{0}); }) == std::vector<std::uint8_t>{0x00U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::int64_t{0}); }) == std::vector<std::uint8_t>{0x00U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::int8_t{127}); }) == std::vector<std::uint8_t>{0x7FU});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::int16_t{128}); }) == std::vector<std::uint8_t>{0xCCU, 0x80U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::int16_t{300}); }) == std::vector<std::uint8_t>{0xCDU, 0x01U, 0x2CU});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::int32_t{70000}); }) == std::vector<std::uint8_t>{0xCEU, 0x00U, 0x01U, 0x11U, 0x70U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::numeric_limits<std::int64_t>::max()); }) ==
            std::vector<std::uint8_t>{0xCFU, 0x7FU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU});

    // Negative fixint (-32..-1)
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::int8_t{-1}); }) == std::vector<std::uint8_t>{0xFFU});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::int8_t{-32}); }) == std::vector<std::uint8_t>{0xE0U});

    // int 8 (-128..-33)
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::int8_t{-33}); }) == std::vector<std::uint8_t>{0xD0U, 0xDFU});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::numeric_limits<std::int8_t>::min()); }) == std::vector<std::uint8_t>{0xD0U, 0x80U});

    // int 16 (-32768..-129)
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::int16_t{-129}); }) == std::vector<std::uint8_t>{0xD1U, 0xFFU, 0x7FU});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::numeric_limits<std::int16_t>::min()); }) == std::vector<std::uint8_t>{0xD1U, 0x80U, 0x00U});

    // int 32 (INT32_MIN..-32769)
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::int32_t{-32769}); }) == std::vector<std::uint8_t>{0xD2U, 0xFFU, 0xFFU, 0x7FU, 0xFFU});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::numeric_limits<std::int32_t>::min()); }) ==
            std::vector<std::uint8_t>{0xD2U, 0x80U, 0x00U, 0x00U, 0x00U});

    // int 64 (INT64_MIN..INT32_MIN-1)
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::int64_t{-2147483649LL}); }) ==
            std::vector<std::uint8_t>{0xD3U, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0x7FU, 0xFFU, 0xFFU, 0xFFU});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::numeric_limits<std::int64_t>::min()); }) ==
            std::vector<std::uint8_t>{0xD3U, 0x80U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U});
}

TEST_CASE("MsgPackWriter encodes IEEE 754 float32 and float64", "[morpheus.serialisation.msgpack.writer]")
{
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(1.0F); }) == std::vector<std::uint8_t>{0xCAU, 0x3FU, 0x80U, 0x00U, 0x00U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(1.0); }) == std::vector<std::uint8_t>{0xCBU, 0x3FU, 0xF0U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(std::numeric_limits<float>::infinity()); }) ==
            std::vector<std::uint8_t>{0xCAU, 0x7FU, 0x80U, 0x00U, 0x00U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(-std::numeric_limits<double>::infinity()); }) ==
            std::vector<std::uint8_t>{0xCBU, 0xFFU, 0xF0U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U});
}

TEST_CASE("MsgPackWriter encodes strings and binary across length tiers", "[morpheus.serialisation.msgpack.writer]")
{
    // fixstr (0..31)
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(""); }) == std::vector<std::uint8_t>{0xA0U});
    REQUIRE(encodeBytes(
                [](MsgPackWriter& w)
                {
                    char const* nullPtr = nullptr;
                    w.write(nullPtr);
                }) == std::vector<std::uint8_t>{0xA0U});
    REQUIRE(encodeBytes(
                [](MsgPackWriter& w)
                {
                    char const* cstr = "hi";
                    w.write(cstr);
                }) == std::vector<std::uint8_t>{0xA2U, 'h', 'i'});

    auto const s31 = encodeBytes([](MsgPackWriter& w) { w.write(std::string(31, 'a')); });
    REQUIRE(s31.size() == 32);
    REQUIRE(s31[0] == 0xBFU);

    // str 8 (32..255)
    auto const s32 = encodeBytes([](MsgPackWriter& w) { w.write(std::string(32, 'b')); });
    REQUIRE(s32.size() == 34);
    REQUIRE(s32[0] == 0xD9U);
    REQUIRE(s32[1] == 32U);

    auto const s255 = encodeBytes([](MsgPackWriter& w) { w.write(std::string(255, 'c')); });
    REQUIRE(s255.size() == 257);
    REQUIRE(s255[0] == 0xD9U);
    REQUIRE(s255[1] == 255U);

    // str 16 (256..65535)
    auto const s256 = encodeBytes([](MsgPackWriter& w) { w.write(std::string(256, 'd')); });
    REQUIRE(s256.size() == 259);
    REQUIRE(s256[0] == 0xDAU);
    REQUIRE(s256[1] == 0x01U);
    REQUIRE(s256[2] == 0x00U);

    auto const s65535 = encodeBytes([](MsgPackWriter& w) { w.write(std::string(65535, 'e')); });
    REQUIRE(s65535.size() == 65538);
    REQUIRE(s65535[0] == 0xDAU);
    REQUIRE(s65535[1] == 0xFFU);
    REQUIRE(s65535[2] == 0xFFU);

    // str 32 (65536+)
    auto const s65536 = encodeBytes([](MsgPackWriter& w) { w.write(std::string(65536, 'f')); });
    REQUIRE(s65536.size() == 65541);
    REQUIRE(s65536[0] == 0xDBU);
    REQUIRE(s65536[1] == 0x00U);
    REQUIRE(s65536[2] == 0x01U);
    REQUIRE(s65536[3] == 0x00U);
    REQUIRE(s65536[4] == 0x00U);

    // bin 8 (0..255)
    std::vector<std::byte> emptyBin;
    REQUIRE(encodeBytes([&](MsgPackWriter& w) { w.write(std::span<std::byte const>{emptyBin}); }) == std::vector<std::uint8_t>{0xC4U, 0x00U});

    std::vector<std::byte> b255(255, std::byte{0xAB});
    auto const encB255 = encodeBytes([&](MsgPackWriter& w) { w.write(std::span<std::byte const>{b255}); });
    REQUIRE(encB255.size() == 257);
    REQUIRE(encB255[0] == 0xC4U);
    REQUIRE(encB255[1] == 255U);

    // bin 16 (256..65535)
    std::vector<std::byte> b256(256, std::byte{0xCD});
    auto const encB256 = encodeBytes([&](MsgPackWriter& w) { w.write(std::span<std::byte const>{b256}); });
    REQUIRE(encB256.size() == 259);
    REQUIRE(encB256[0] == 0xC5U);
    REQUIRE(encB256[1] == 0x01U);
    REQUIRE(encB256[2] == 0x00U);

    std::vector<std::byte> b65535(65535, std::byte{0xEF});
    auto const encB65535 = encodeBytes([&](MsgPackWriter& w) { w.write(std::span<std::byte const>{b65535}); });
    REQUIRE(encB65535.size() == 65538);
    REQUIRE(encB65535[0] == 0xC5U);
    REQUIRE(encB65535[1] == 0xFFU);
    REQUIRE(encB65535[2] == 0xFFU);

    // bin 32 (65536+)
    std::vector<std::byte> b65536(65536, std::byte{0x12});
    auto const encB65536 = encodeBytes([&](MsgPackWriter& w) { w.write(std::span<std::byte const>{b65536}); });
    REQUIRE(encB65536.size() == 65541);
    REQUIRE(encB65536[0] == 0xC6U);
    REQUIRE(encB65536[1] == 0x00U);
    REQUIRE(encB65536[2] == 0x01U);
    REQUIRE(encB65536[3] == 0x00U);
    REQUIRE(encB65536[4] == 0x00U);
}

TEST_CASE("MsgPackWriter encodes sequences and composites across size tiers", "[morpheus.serialisation.msgpack.writer]")
{
    // Empty known-size sequence
    REQUIRE(encodeBytes(
                [](MsgPackWriter& w)
                {
                    w.beginSequence(0);
                    w.endSequence();
                }) == std::vector<std::uint8_t>{0x90U});

    // fixarray boundary (15) and array16 boundary (16)
    auto const arr15 = encodeBytes(
        [](MsgPackWriter& w)
        {
            w.beginSequence(15);
            for (std::uint8_t i = 0; i < 15; ++i)
                w.write(i);
            w.endSequence();
        });
    REQUIRE(arr15[0] == 0x9FU);
    REQUIRE(arr15.size() == 16);

    auto const arr16 = encodeBytes(
        [](MsgPackWriter& w)
        {
            w.beginSequence(16);
            for (std::uint8_t i = 0; i < 16; ++i)
                w.write(i);
            w.endSequence();
        });
    REQUIRE(arr16[0] == 0xDCU);
    REQUIRE(arr16[1] == 0x00U);
    REQUIRE(arr16[2] == 0x10U);
    REQUIRE(arr16.size() == 19);

    // array16 max (65535) and array32 header (65536, UINT32_MAX)
    auto const arr65535Header = encodeBytes(
        [](MsgPackWriter& w)
        {
            w.beginSequence(65535);
            w.endSequence();
        });
    REQUIRE(arr65535Header == std::vector<std::uint8_t>{0xDCU, 0xFFU, 0xFFU});

    auto const arr65536Header = encodeBytes(
        [](MsgPackWriter& w)
        {
            w.beginSequence(65536);
            w.endSequence();
        });
    REQUIRE(arr65536Header == std::vector<std::uint8_t>{0xDDU, 0x00U, 0x01U, 0x00U, 0x00U});

    auto const arrMaxHeader = encodeBytes(
        [](MsgPackWriter& w)
        {
            w.beginSequence(std::numeric_limits<std::uint32_t>::max());
            w.endSequence();
        });
    REQUIRE(arrMaxHeader == std::vector<std::uint8_t>{0xDDU, 0xFFU, 0xFFU, 0xFFU, 0xFFU});

    // Non-fixed-width integral forwarding and mutable char buffers
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(42LL); }) == std::vector<std::uint8_t>{42U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write(42ULL); }) == std::vector<std::uint8_t>{42U});
    REQUIRE(encodeBytes([](MsgPackWriter& w) { w.write('A'); }) == std::vector<std::uint8_t>{65U});
    {
        char mutableBuf[8] = "abc";
        REQUIRE(encodeBytes([&](MsgPackWriter& w) { w.write(mutableBuf); }) == std::vector<std::uint8_t>{0xA3U, 'a', 'b', 'c'});

        char fullBuf[4] = {'a', 'b', 'c', 'd'};
        REQUIRE(encodeBytes([&](MsgPackWriter& w) { w.write(fullBuf); }) == std::vector<std::uint8_t>{0xA4U, 'a', 'b', 'c', 'd'});
    }

    // Unknown-size sequence containing composite, known-size sequence, nullable, and scalar
    auto const unknownSeq = encodeBytes(
        [](MsgPackWriter& w)
        {
            w.beginSequence();
            w.beginComposite();
            w.beginValue("k");
            w.write(std::uint8_t{1});
            w.endValue();
            w.endComposite();
            w.beginSequence(2);
            w.write(std::uint8_t{2});
            w.write(std::uint8_t{3});
            w.endSequence();
            w.beginNullable(true);
            w.endNullable();
            w.write(std::uint8_t{4});
            w.endSequence();
        });
    REQUIRE(unknownSeq == std::vector<std::uint8_t>{0x94U, 0x81U, 0xA1U, 'k', 0x01U, 0x92U, 0x02U, 0x03U, 0xC0U, 0x04U});

    // Composites: empty, fixmap(15), map16(16)
    REQUIRE(encodeBytes(
                [](MsgPackWriter& w)
                {
                    w.beginComposite();
                    w.endComposite();
                }) == std::vector<std::uint8_t>{0x80U});

    auto const map15 = encodeBytes(
        [](MsgPackWriter& w)
        {
            w.beginComposite();
            for (int i = 0; i < 15; ++i)
            {
                w.beginValue("k");
                w.write(std::uint8_t{1});
                w.endValue();
            }
            w.endComposite();
        });
    REQUIRE(map15[0] == 0x8FU);

    auto const map16 = encodeBytes(
        [](MsgPackWriter& w)
        {
            w.beginComposite();
            for (int i = 0; i < 16; ++i)
            {
                w.beginValue("k");
                w.write(std::uint8_t{1});
                w.endValue();
            }
            w.endComposite();
        });
    REQUIRE(map16[0] == 0xDEU);
    REQUIRE(map16[1] == 0x00U);
    REQUIRE(map16[2] == 0x10U);

    auto const map65535 = encodeBytes(
        [](MsgPackWriter& w)
        {
            w.beginComposite();
            for (std::size_t i = 0; i < 65535; ++i)
            {
                w.beginValue("");
                w.write(std::uint8_t{0});
                w.endValue();
            }
            w.endComposite();
        });
    REQUIRE(map65535[0] == 0xDEU);
    REQUIRE(map65535[1] == 0xFFU);
    REQUIRE(map65535[2] == 0xFFU);

    auto const map65536 = encodeBytes(
        [](MsgPackWriter& w)
        {
            w.beginComposite();
            for (std::size_t i = 0; i < 65536; ++i)
            {
                w.beginValue("");
                w.write(std::uint8_t{0});
                w.endValue();
            }
            w.endComposite();
        });
    REQUIRE(map65536[0] == 0xDFU);
    REQUIRE(map65536[1] == 0x00U);
    REQUIRE(map65536[2] == 0x01U);
    REQUIRE(map65536[3] == 0x00U);
    REQUIRE(map65536[4] == 0x00U);
}

TEST_CASE("MsgPackWriter reports structural, overflow, and stream errors", "[morpheus.serialisation.msgpack.writer.errors]")
{
    SECTION("Structural misuse throws MsgPackException")
    {
        std::ostringstream oss;
        MsgPackWriter writer{oss};

        REQUIRE_THROWS_AS(writer.beginValue("x"), MsgPackException);
        REQUIRE_THROWS_AS(writer.endComposite(), MsgPackException);
        REQUIRE_THROWS_AS(writer.endSequence(), MsgPackException);

        writer.beginComposite();
        REQUIRE_THROWS_AS(writer.endSequence(), MsgPackException);
        writer.endComposite();

        writer.beginSequence(0);
        REQUIRE_THROWS_AS(writer.beginValue("x"), MsgPackException);
        REQUIRE_THROWS_AS(writer.endComposite(), MsgPackException);
        writer.endSequence();
    }

    SECTION("Array size exceeding 32-bit limit throws MsgPackException")
    {
        std::ostringstream oss;
        MsgPackWriter writer{oss};
        constexpr auto tooLarge = static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()) + 1U;
        REQUIRE_THROWS_AS(writer.beginSequence(tooLarge), MsgPackException);
    }

    SECTION("Nested nullable depth 255 succeeds and 256 throws MsgPackException")
    {
        REQUIRE(encodeBytes(
                    [](MsgPackWriter& w)
                    {
                        for (std::size_t i = 0; i < 255; ++i)
                            w.beginNullable(false);
                        w.beginNullable(true);
                        for (std::size_t i = 0; i < 256; ++i)
                            w.endNullable();
                    }) == std::vector<std::uint8_t>{0xD4U, 0x01U, 0xFFU});

        std::ostringstream oss;
        MsgPackWriter writer{oss};
        for (std::size_t i = 0; i < 256; ++i)
            writer.beginNullable(false);
        REQUIRE_THROWS_AS(writer.beginNullable(true), MsgPackException);
    }

    SECTION("Failing output stream throws MsgPackException")
    {
        FailingStreamBuf buf;
        std::ostream failingStream(&buf);
        MsgPackWriter writer{failingStream};
        REQUIRE_THROWS_AS(writer.write(std::uint8_t{42}), MsgPackException);
    }

    SECTION("Exception unwinding in endComposite and endSequence does not terminate")
    {
        struct UnwindGuard
        {
            MsgPackWriter& writer;
            bool isComposite;
            ~UnwindGuard()
            {
                if (isComposite)
                    writer.endComposite();
                else
                    writer.endSequence();
            }
        };

        std::ostringstream oss;
        MsgPackWriter writer{oss};
        // Unwinding endComposite() pops matching Composite frame
        REQUIRE_THROWS_AS((
                              [&]
                              {
                                  writer.beginComposite();
                                  UnwindGuard guard{writer, true};
                                  throw MsgPackException("boom");
                              }()),
                          MsgPackException);
        REQUIRE_THROWS_AS(writer.endComposite(), MsgPackException);

        // Unwinding endComposite() does NOT pop a Sequence frame
        REQUIRE_THROWS_AS((
                              [&]
                              {
                                  writer.beginSequence();
                                  UnwindGuard guard{writer, true};
                                  throw MsgPackException("boom");
                              }()),
                          MsgPackException);
        REQUIRE_NOTHROW(writer.endSequence());

        // Unwinding endSequence() pops matching Sequence frame
        REQUIRE_THROWS_AS((
                              [&]
                              {
                                  writer.beginSequence();
                                  UnwindGuard guard{writer, false};
                                  throw MsgPackException("boom");
                              }()),
                          MsgPackException);
        REQUIRE_THROWS_AS(writer.endSequence(), MsgPackException);

        // Unwinding endSequence() does NOT pop a Composite frame
        REQUIRE_THROWS_AS((
                              [&]
                              {
                                  writer.beginComposite();
                                  UnwindGuard guard{writer, false};
                                  throw MsgPackException("boom");
                              }()),
                          MsgPackException);
        REQUIRE_NOTHROW(writer.endComposite());
    }
}

} // namespace morpheus::serialisation
