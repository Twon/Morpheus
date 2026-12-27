#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/conformance/value_types.hpp"
#include "morpheus/core/serialisation/adapters/aggregate.hpp"
#include "morpheus/core/serialisation/adapters/boost/dynamic_bitset.hpp"
#include "morpheus/core/serialisation/adapters/boost/uuid.hpp"
#include "morpheus/core/serialisation/adapters/hex.hpp"
#include "morpheus/core/serialisation/adapters/std/bitset.hpp"
#include "morpheus/core/serialisation/adapters/std/chrono.hpp"
#include "morpheus/core/serialisation/adapters/std/indirect.hpp"
#include "morpheus/core/serialisation/adapters/std/map.hpp"
#include "morpheus/core/serialisation/adapters/std/monostate.hpp"
#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/pair.hpp"
#include "morpheus/core/serialisation/adapters/std/tuple.hpp"
#include "morpheus/core/serialisation/adapters/std/unique_ptr.hpp"
#include "morpheus/core/serialisation/adapters/std/variant.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"
#include "morpheus/core/serialisation/text_writer.hpp"
#include "morpheus/serialisation/types/simple_tuple.hpp"

#include <boost/uuid/uuid.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <bitset>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#if __has_include(<spanstream>)
    #include <spanstream>
#endif
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace morpheus::serialisation
{

namespace
{

template <class T>
std::string serialiseText(T const& value, TextFormat const format = TextFormat::Indented, BinaryEncoding const encoding = BinaryEncoding::Base64)
{
    std::ostringstream oss;
    TextWriteSerialiser serialiser{std::in_place, oss, format, encoding};
    serialiser.serialise(value);
    return oss.str();
}

} // namespace

TEMPLATE_TEST_CASE("Text writer can write single native types across all formats",
                   "[morpheus.serialisation.text_writer.native]",
                   bool,
                   std::int8_t,
                   std::uint8_t,
                   std::int16_t,
                   std::uint16_t,
                   std::int32_t,
                   std::uint32_t,
                   std::int64_t,
                   std::uint64_t,
                   float,
                   double)
{
    for (auto const format : {TextFormat::Compact, TextFormat::Indented, TextFormat::Tree})
    {
        if constexpr (std::is_integral_v<TestType>)
        {
            REQUIRE(serialiseText(std::numeric_limits<TestType>::min(), format) == conf::fmt::format("{}", std::numeric_limits<TestType>::min()));
            REQUIRE(serialiseText(std::numeric_limits<TestType>::lowest(), format) == conf::fmt::format("{}", std::numeric_limits<TestType>::lowest()));
            REQUIRE(serialiseText(std::numeric_limits<TestType>::max(), format) == conf::fmt::format("{}", std::numeric_limits<TestType>::max()));
        }
        else if constexpr (std::is_floating_point_v<TestType>)
        {
            REQUIRE(serialiseText(TestType(0), format) == "0");
            REQUIRE(serialiseText(TestType(-0.0), format) == "0");
            REQUIRE(serialiseText(TestType(2.75), format) == "2.75");
            REQUIRE(serialiseText(TestType(-2.75), format) == "-2.75");
            REQUIRE(serialiseText(std::numeric_limits<TestType>::infinity(), format) == "Infinity");
            REQUIRE(serialiseText(-std::numeric_limits<TestType>::infinity(), format) == "-Infinity");
            REQUIRE(serialiseText(std::numeric_limits<TestType>::quiet_NaN(), format) == "NaN");
        }
    }
}

TEST_CASE("Text writer formats strings and byte buffers across modes and binary encodings", "[morpheus.serialisation.text_writer.strings_and_bytes]")
{
    SECTION("Strings")
    {
        REQUIRE(serialiseText(std::string("Hello World"), TextFormat::Compact) == "11 Hello World");
        REQUIRE(serialiseText(std::string(""), TextFormat::Compact) == "0");
        REQUIRE(serialiseText(std::string("Hello World"), TextFormat::Indented) == R"("Hello World")");
        REQUIRE(serialiseText(std::string("a\nb\rc\td\"e\\f"), TextFormat::Indented) == R"("a\nb\rc\td\"e\\f")");
        std::string const withControl{"\0\x01\x1F\x7F", 4};
        REQUIRE(serialiseText(withControl, TextFormat::Indented) == R"("\0\x01\x1F\x7F")");
        REQUIRE(serialiseText(std::string(""), TextFormat::Tree) == R"("")");

        char const* const cstr = "from_cstr";
        char const* const nullCstr = nullptr;
        REQUIRE(serialiseText(cstr, TextFormat::Indented) == R"("from_cstr")");
        REQUIRE(serialiseText(cstr, TextFormat::Compact) == "9 from_cstr");
        REQUIRE(serialiseText(nullCstr, TextFormat::Indented) == R"("")");
        REQUIRE(serialiseText(true, TextFormat::Indented) == "true");

        // String literals with embedded NUL must select the length-preserving array overload
        std::ostringstream ossNul;
        TextWriter nulWriter{ossNul, TextFormat::Indented};
        nulWriter.write("a\0b");
        REQUIRE(ossNul.str() == R"("a\0b")");
    }

    SECTION("Nested nullables")
    {
        for (auto const format : {TextFormat::Indented, TextFormat::Tree})
        {
            std::ostringstream ossNull;
            TextWriter wNull{ossNull, format};
            wNull.beginNullable(true);
            wNull.endNullable();
            REQUIRE(ossNull.str() == "null");

            std::ostringstream ossSomeNull;
            TextWriter wSomeNull{ossSomeNull, format};
            wSomeNull.beginNullable(false);
            wSomeNull.beginNullable(true);
            wSomeNull.endNullable();
            wSomeNull.endNullable();
            REQUIRE(ossSomeNull.str() == "some(null)");

            std::ostringstream ossSomeSomeNull;
            TextWriter wSomeSomeNull{ossSomeSomeNull, format};
            wSomeSomeNull.beginNullable(false);
            wSomeSomeNull.beginNullable(false);
            wSomeSomeNull.beginNullable(true);
            wSomeSomeNull.endNullable();
            wSomeSomeNull.endNullable();
            wSomeSomeNull.endNullable();
            REQUIRE(ossSomeSomeNull.str() == "some(some(null))");

            std::ostringstream ossSomeVal;
            TextWriter wSomeVal{ossSomeVal, format};
            wSomeVal.beginNullable(false);
            wSomeVal.beginNullable(false);
            wSomeVal.write(std::int32_t{42});
            wSomeVal.endNullable();
            wSomeVal.endNullable();
            REQUIRE(ossSomeVal.str() == "42");
        }
    }

    SECTION("Byte buffers with Base64 and Hex")
    {
        std::vector<std::byte> const bytes{std::byte{10}, std::byte{20}, std::byte{30}};
        REQUIRE(serialiseText(bytes, TextFormat::Compact, BinaryEncoding::Base64) == "4 ChQe");
        REQUIRE(serialiseText(bytes, TextFormat::Compact, BinaryEncoding::Hex) == "6 0A141E");
        REQUIRE(serialiseText(bytes, TextFormat::Indented, BinaryEncoding::Base64) == R"("ChQe")");
        REQUIRE(serialiseText(bytes, TextFormat::Indented, BinaryEncoding::Hex) == R"("0A141E")");
        REQUIRE(serialiseText(bytes, TextFormat::Tree, BinaryEncoding::Base64) == R"("ChQe")");
        REQUIRE(serialiseText(bytes, TextFormat::Tree, BinaryEncoding::Hex) == R"("0A141E")");
    }

    SECTION("Single byte")
    {
        REQUIRE(serialiseText(std::byte{42}, TextFormat::Compact) == "42");
        REQUIRE(serialiseText(std::byte{42}, TextFormat::Indented) == "42");
        REQUIRE(serialiseText(std::byte{42}, TextFormat::Tree) == "42");
    }
}

TEST_CASE("Text writer formats composites and sequences in Indented mode", "[morpheus.serialisation.text_writer.indented]")
{
    SECTION("Empty composite and empty sequence")
    {
        REQUIRE(serialiseText(std::monostate{}, TextFormat::Indented) == "{}");
        REQUIRE(serialiseText(std::vector<int>{}, TextFormat::Indented) == "[]");
    }

    SECTION("Simple composite")
    {
        std::ostringstream oss;
        TextWriter writer{oss, TextFormat::Indented};
        writer.beginComposite();
        writer.beginValue("name");
        writer.write("Morpheus");
        writer.endValue();
        writer.beginValue("count");
        writer.write(std::int32_t{3});
        writer.endValue();
        writer.beginValue("empty");
        writer.beginNullable(true);
        writer.endNullable();
        writer.endValue();
        writer.endComposite();

        REQUIRE(oss.str() == "name: \"Morpheus\"\ncount: 3\nempty: null");
    }

    SECTION("Range of composites")
    {
        auto const value = std::vector<testing::SimpleTuple>{
            {1,  true,    {std::byte{1}, std::byte{2}, std::byte{3}}},
            {2, false, {std::byte{10}, std::byte{20}, std::byte{30}}}
        };
        std::string_view const expected = "-\n"
                                          "  first: 1\n"
                                          "  second: true\n"
                                          "  data: \"AQID\"\n"
                                          "-\n"
                                          "  first: 2\n"
                                          "  second: false\n"
                                          "  data: \"ChQe\"";
        REQUIRE(serialiseText(value, TextFormat::Indented) == expected);
    }

    SECTION("Quoted keys, nested empty containers, and deep indentation")
    {
        std::ostringstream oss;
        TextWriter writer{oss, TextFormat::Indented};
        writer.beginComposite();
        writer.beginValue("");
        writer.write(std::int32_t{1});
        writer.endValue();
        writer.beginValue("has space");
        writer.write(std::int32_t{2});
        writer.endValue();
        writer.beginValue("has:colon");
        writer.write(std::int32_t{3});
        writer.endValue();
        writer.beginValue("has\"quote");
        writer.write(std::int32_t{4});
        writer.endValue();
        writer.beginValue("has\\slash");
        writer.write(std::int32_t{5});
        writer.endValue();
        writer.beginValue("has\x7F"
                          "del");
        writer.write(std::int32_t{6});
        writer.endValue();
        writer.beginValue("emptyObj");
        writer.beginComposite();
        writer.endComposite();
        writer.endValue();
        writer.beginValue("emptySeq");
        writer.beginSequence(0);
        writer.endSequence();
        writer.endValue();
        writer.beginValue("deep");
        writer.beginSequence(1);
        writer.beginComposite();
        writer.beginValue("leaf");
        writer.write(std::int32_t{99});
        writer.endValue();
        writer.endComposite();
        writer.endSequence();
        writer.endValue();
        writer.endComposite();

        std::string_view const expected = "\"\": 1\n"
                                          "\"has space\": 2\n"
                                          "\"has:colon\": 3\n"
                                          "\"has\\\"quote\": 4\n"
                                          "\"has\\\\slash\": 5\n"
                                          "\"has\\x7Fdel\": 6\n"
                                          "emptyObj: {}\n"
                                          "emptySeq: []\n"
                                          "deep:\n"
                                          "  -\n"
                                          "    leaf: 99";
        REQUIRE(oss.str() == expected);
    }
}

TEST_CASE("Text writer formats composites and sequences in Tree mode", "[morpheus.serialisation.text_writer.tree]")
{
    SECTION("Empty composite and empty sequence")
    {
        REQUIRE(serialiseText(std::monostate{}, TextFormat::Tree) == "{}");
        REQUIRE(serialiseText(std::vector<int>{}, TextFormat::Tree) == "[]");
    }

    SECTION("Composite with nested sequence and nullable")
    {
        std::ostringstream oss;
        TextWriter writer{oss, TextFormat::Tree};
        writer.beginComposite();
        writer.beginValue("name");
        writer.write("Morpheus Engine");
        writer.endValue();
        writer.beginValue("ids");
        writer.beginSequence(3);
        writer.write(std::int32_t{1});
        writer.write(std::int32_t{2});
        writer.write(std::int32_t{3});
        writer.endSequence();
        writer.endValue();
        writer.beginValue("retries");
        writer.beginNullable(true);
        writer.endNullable();
        writer.endValue();
        writer.endComposite();

        std::string_view const expected = "├─ name: \"Morpheus Engine\"\n"
                                          "├─ ids:\n"
                                          "│  ├─ 1\n"
                                          "│  ├─ 2\n"
                                          "│  └─ 3\n"
                                          "└─ retries: null";
        REQUIRE(oss.str() == expected);
    }

    SECTION("Range of composites")
    {
        auto const value = std::vector<testing::SimpleTuple>{
            {1,  true,    {std::byte{1}, std::byte{2}, std::byte{3}}},
            {2, false, {std::byte{10}, std::byte{20}, std::byte{30}}}
        };
        std::string_view const expected = "├─\n"
                                          "│  ├─ first: 1\n"
                                          "│  ├─ second: true\n"
                                          "│  └─ data: \"AQID\"\n"
                                          "└─\n"
                                          "   ├─ first: 2\n"
                                          "   ├─ second: false\n"
                                          "   └─ data: \"ChQe\"";
        REQUIRE(serialiseText(value, TextFormat::Tree) == expected);
    }

    SECTION("Nested empty containers and quoted keys in Tree mode")
    {
        std::ostringstream oss;
        TextWriter writer{oss, TextFormat::Tree};
        writer.beginComposite();
        writer.beginValue("my key");
        writer.beginComposite();
        writer.endComposite();
        writer.endValue();
        writer.beginValue("emptySeq");
        writer.beginSequence(0);
        writer.endSequence();
        writer.endValue();
        writer.endComposite();

        std::string_view const expected = "├─ \"my key\": {}\n"
                                          "└─ emptySeq: []";
        REQUIRE(oss.str() == expected);
    }
}

TEST_CASE("Text writer formats Compact mode", "[morpheus.serialisation.text_writer.compact]")
{
    auto const value = std::vector<testing::SimpleTuple>{
        {1,  true,    {std::byte{1}, std::byte{2}, std::byte{3}}},
        {2, false, {std::byte{10}, std::byte{20}, std::byte{30}}}
    };
    REQUIRE(serialiseText(value, TextFormat::Compact) == "2 1 true 4 AQID 2 false 4 ChQe");
}

TEST_CASE("Text writer handles error cases", "[morpheus.serialisation.text_writer.error_handling]")
{
    SECTION("Compact mode requires known sequence size")
    {
        std::ostringstream oss;
        TextWriter writer{oss, TextFormat::Compact};
        REQUIRE_THROWS_AS(writer.beginSequence(std::nullopt), TextException);
    }

    SECTION("Mismatched container calls throw TextException")
    {
        for (auto const format : {TextFormat::Indented, TextFormat::Tree})
        {
            std::ostringstream oss;
            TextWriter writer{oss, format};
            REQUIRE_THROWS_AS(writer.endComposite(), TextException);
            REQUIRE_THROWS_AS(writer.endSequence(), TextException);
            REQUIRE_THROWS_AS(writer.beginValue("orphan"), TextException);
        }

        std::ostringstream oss;
        TextWriter treeWriter{oss, TextFormat::Tree};
        treeWriter.beginComposite();
        REQUIRE_THROWS_AS(treeWriter.write(std::int32_t{1}), TextException);
    }

#if (__cpp_lib_spanstream >= 202106L)
    SECTION("Exhausted output stream throws TextException")
    {
        std::array<char, 4> storage{};
        std::ospanstream oss{std::span{storage}};
        TextWriter writer{oss, TextFormat::Compact};
        REQUIRE_THROWS_AS(writer.write("String longer than 4 bytes"), TextException);

        std::array<char, 1> tiny{};
        std::ospanstream tinyStream{std::span{tiny}};
        TextWriter tinyWriter{tinyStream, TextFormat::Compact};
        tinyWriter.write(std::int32_t{1});
        REQUIRE_THROWS_AS(tinyWriter.write(std::int32_t{2}), TextException);
    }
#endif
}

} // namespace morpheus::serialisation
