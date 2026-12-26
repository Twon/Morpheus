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
#include "morpheus/core/serialisation/text_reader.hpp"
#include "morpheus/serialisation/types/simple_tuple.hpp"

#include <boost/uuid/uuid.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <streambuf>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace morpheus::serialisation
{

namespace
{

template <typename T>
T deserialiseText(std::string_view const input, TextFormat const format = TextFormat::Indented, BinaryEncoding const encoding = BinaryEncoding::Base64)
{
    std::istringstream iss{std::string{input}};
    TextReadSerialiser serialiser{std::in_place, iss, format, encoding};
    return serialiser.template deserialise<T>();
}

} // namespace

TEST_CASE("Text reader special member functions", "[morpheus.serialisation.text_reader.special_member_functions]")
{
    STATIC_REQUIRE(std::is_constructible_v<TextReader, std::istream&, TextFormat, BinaryEncoding>);
    STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<TextReader>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<TextReader>);
    STATIC_REQUIRE(std::is_move_constructible_v<TextReader>);
    STATIC_REQUIRE(std::is_move_assignable_v<TextReader>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<TextReader>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<TextReader>);
}

TEMPLATE_TEST_CASE("Text reader can read single native types across all formats",
                   "[morpheus.serialisation.text_reader.native]",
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
            using Limits = std::numeric_limits<TestType>;
            REQUIRE(deserialiseText<TestType>(conf::fmt::format("{}", Limits::min()), format) == Limits::min());
            REQUIRE(deserialiseText<TestType>(conf::fmt::format("{}", Limits::lowest()), format) == Limits::lowest());
            REQUIRE(deserialiseText<TestType>(conf::fmt::format("{}", Limits::max()), format) == Limits::max());
        }
        else if constexpr (std::is_floating_point_v<TestType>)
        {
            REQUIRE(deserialiseText<TestType>("0", format) == TestType(0));
            REQUIRE(deserialiseText<TestType>("-0", format) == TestType(0));
            REQUIRE(deserialiseText<TestType>("2.75", format) == TestType(2.75));
            REQUIRE(deserialiseText<TestType>("-2.75", format) == TestType(-2.75));
            auto const posInf = deserialiseText<TestType>("Infinity", format);
            auto const negInf = deserialiseText<TestType>("-Infinity", format);
            REQUIRE((std::isinf(posInf) && posInf > TestType(0)));
            REQUIRE((std::isinf(negInf) && negInf < TestType(0)));
            REQUIRE(std::isnan(deserialiseText<TestType>("NaN", format)));
        }
    }
}

TEST_CASE("Text reader parses Indented, Tree, and Compact composite ranges", "[morpheus.serialisation.text_reader.composites]")
{
    std::vector<testing::SimpleTuple> const expected{
        {1,  true,    {std::byte{1}, std::byte{2}, std::byte{3}}},
        {2, false, {std::byte{10}, std::byte{20}, std::byte{30}}}
    };

    SECTION("Indented")
    {
        std::string_view const input = "-\n"
                                       "  first: 1\n"
                                       "  second: true\n"
                                       "  data: \"AQID\"\n"
                                       "-\n"
                                       "  first: 2\n"
                                       "  second: false\n"
                                       "  data: \"ChQe\"";
        REQUIRE(deserialiseText<std::vector<testing::SimpleTuple>>(input, TextFormat::Indented) == expected);
    }

    SECTION("Indented with CRLF line endings")
    {
        std::string_view const input = "-\r\n"
                                       "  first: 1\r\n"
                                       "  second: true\r\n"
                                       "  data: \"AQID\"\r\n"
                                       "-\r\n"
                                       "  first: 2\r\n"
                                       "  second: false\r\n"
                                       "  data: \"ChQe\"\r\n";
        REQUIRE(deserialiseText<std::vector<testing::SimpleTuple>>(input, TextFormat::Indented) == expected);
    }

    SECTION("Tree")
    {
        std::string_view const input = "├─\n"
                                       "│  ├─ first: 1\n"
                                       "│  ├─ second: true\n"
                                       "│  └─ data: \"AQID\"\n"
                                       "└─\n"
                                       "   ├─ first: 2\n"
                                       "   ├─ second: false\n"
                                       "   └─ data: \"ChQe\"";
        REQUIRE(deserialiseText<std::vector<testing::SimpleTuple>>(input, TextFormat::Tree) == expected);
    }

    SECTION("Compact")
    {
        REQUIRE(deserialiseText<std::vector<testing::SimpleTuple>>("2 1 true 4 AQID 2 false 4 ChQe", TextFormat::Compact) == expected);
    }

    SECTION("String escapes, hex escapes, and quoted keys")
    {
        std::string const expectedStr{"\r\0\x09\x10\xAF\xaf\x01\x1F\x7F", 9};
        REQUIRE(deserialiseText<std::string>(R"("\r\0\x09\x10\xAF\xaf\x01\x1F\x7F")", TextFormat::Indented) == expectedStr);
        REQUIRE(deserialiseText<std::string>(R"("\r\0\x09\x10\xAF\xaf\x01\x1F\x7F")", TextFormat::Tree) == expectedStr);

        for (auto const format : {TextFormat::Indented, TextFormat::Tree})
        {
            std::string const input =
                (format == TextFormat::Indented) ? "\"my key\": 42\nemptyObj: {}\nemptySeq: []" : "├─ \"my key\": 42\n├─ emptyObj: {}\n└─ emptySeq: []";
            std::istringstream iss{input};
            TextReader reader{iss, format};
            reader.beginComposite();
            reader.beginValue("my key");
            REQUIRE(reader.read<std::int32_t>() == 42);
            reader.endValue();
            reader.beginValue("emptyObj");
            reader.beginComposite();
            reader.endComposite();
            reader.endValue();
            reader.beginValue("emptySeq");
            reader.beginSequence();
            reader.endSequence();
            reader.endValue();
            reader.endComposite();
        }
    }

    SECTION("Multi-chunk compact string (> 64 KiB)")
    {
        std::string const large(70000, 'x');
        std::string const input = "70000 " + large;
        REQUIRE(deserialiseText<std::string>(input, TextFormat::Compact) == large);
    }
}

TEST_CASE("Text reader supports Hex adapter", "[morpheus.serialisation.text_reader.hex_adapter]")
{
    for (auto const format : {TextFormat::Compact, TextFormat::Indented, TextFormat::Tree})
    {
        std::string const input = (format == TextFormat::Compact) ? "4 0xB4" : R"("0xB4")";
        std::istringstream iss{input};
        TextReadSerialiser serialiser{std::in_place, iss, format};
        std::byte value{};
        deserialise(serialiser, Hex{value});
        REQUIRE(value == std::byte{0xB4});
    }
}

TEST_CASE("Text reader rejects malformed inputs with TextException", "[morpheus.serialisation.text_reader.error_handling]")
{
    SECTION("Scalar type mismatches and overflow")
    {
        for (auto const format : {TextFormat::Compact, TextFormat::Indented, TextFormat::Tree})
        {
            REQUIRE_THROWS_AS(deserialiseText<bool>("", format), TextException);
            REQUIRE_THROWS_AS(deserialiseText<bool>("yes", format), TextException);
            REQUIRE_THROWS_AS(deserialiseText<std::int32_t>("not_an_int", format), TextException);
            REQUIRE_THROWS_AS(deserialiseText<std::uint8_t>("999", format), TextException);
            REQUIRE_THROWS_AS(deserialiseText<double>("not_a_float", format), TextException);
        }
    }

    SECTION("Invalid strings and escapes")
    {
        REQUIRE_THROWS_AS(deserialiseText<std::string>("unquoted", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::string>(R"("unterminated)", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::string>("\"\\", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::string>(R"("\q")", TextFormat::Indented), TextException);
        using Catch::Matchers::ContainsSubstring;
        REQUIRE_THROWS_WITH(deserialiseText<std::string>(R"("\x")", TextFormat::Indented), ContainsSubstring("Truncated hex escape"));
        REQUIRE_THROWS_WITH(deserialiseText<std::string>("\"\\x1", TextFormat::Indented), ContainsSubstring("Truncated hex escape"));
        REQUIRE_THROWS_WITH(deserialiseText<std::string>(R"("\x1")", TextFormat::Indented), ContainsSubstring("Invalid hex escape"));
        REQUIRE_THROWS_WITH(deserialiseText<std::string>("\"\\x01", TextFormat::Indented), ContainsSubstring("Unterminated quoted string"));
        REQUIRE_THROWS_AS(deserialiseText<std::string>(R"("\xG0")", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::string>(R"("\x0G")", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::string>(R"("\xZZ")", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::string>(R"("hello"extra)", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::string>("10 short", TextFormat::Compact), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::string>("3abc", TextFormat::Compact), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::string>("3", TextFormat::Compact), TextException);

        // Empty inline token passed to parseQuotedString
        std::istringstream iss{"k: "};
        TextReader reader{iss, TextFormat::Indented};
        reader.beginComposite();
        reader.beginValue("k");
        REQUIRE_THROWS_AS(reader.read<std::string>(), TextException);
    }

    SECTION("Invalid binary encodings")
    {
        REQUIRE_THROWS_AS(deserialiseText<std::vector<std::byte>>(R"("!!!")", TextFormat::Indented, BinaryEncoding::Base64), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::vector<std::byte>>(R"("0G")", TextFormat::Indented, BinaryEncoding::Hex), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::vector<std::byte>>("3 !!!", TextFormat::Compact, BinaryEncoding::Base64), TextException);
    }

    SECTION("Structural errors in Indented and Tree modes")
    {
        REQUIRE_THROWS_AS((deserialiseText<std::pair<int, int>>("- 1\n- 2\n- 3", TextFormat::Indented)), TextException);
        REQUIRE_THROWS_AS((deserialiseText<std::pair<int, int>>("- 1", TextFormat::Indented)), TextException);
        REQUIRE_THROWS_AS((deserialiseText<std::pair<int, int>>("- 1\nnot_a_branch", TextFormat::Indented)), TextException);
        REQUIRE_THROWS_AS((deserialiseText<std::vector<int>>("- 1\n  - 2", TextFormat::Indented)), TextException);
        REQUIRE_THROWS_AS((deserialiseText<std::vector<int>>("└─ 1\n   └─ 2", TextFormat::Tree)), TextException);
        REQUIRE_THROWS_AS((deserialiseText<conf::vt::indirect<std::vector<int>>>("value:\n  - nope", TextFormat::Indented)), TextException);
        {
            // Verify composite unwinding pops unfinished inner Sequence frame cleanly so outer composite remains intact
            std::istringstream iss{"inner:\n  value:\n    - nope\nnext: 42"};
            TextReadSerialiser serialiser{std::in_place, iss, TextFormat::Indented};
            auto outerScope = makeScopedComposite(serialiser.reader());
            REQUIRE_THROWS_AS(serialiser.deserialise<conf::vt::indirect<std::vector<int>>>("inner"), TextException);
            REQUIRE(serialiser.deserialise<int>("next") == 42);
        }
        REQUIRE_THROWS_AS((deserialiseText<std::pair<int, int>>("├─ 1\n├─ 2\n└─ 3", TextFormat::Tree)), TextException);
        REQUIRE_THROWS_AS(deserialiseText<testing::SimpleTuple>("wrong_key: 1\nsecond: true\ndata: \"AQID\"", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<testing::SimpleTuple>("   first: 1\nsecond: true\ndata: \"AQID\"", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<testing::SimpleTuple>("first: 1\n  second: true\ndata: \"AQID\"", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<testing::SimpleTuple>("first 1", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<testing::SimpleTuple>("first:1", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<testing::SimpleTuple>("first:\n  a: 1", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<testing::SimpleTuple>("├─ wrong: 1\n├─ second: true\n└─ data: \"AQID\"", TextFormat::Tree), TextException);
        REQUIRE_THROWS_AS(deserialiseText<testing::SimpleTuple>("├─first: 1", TextFormat::Tree), TextException);
        REQUIRE_THROWS_AS(deserialiseText<testing::SimpleTuple>("└─first: 1", TextFormat::Tree), TextException);
        REQUIRE_THROWS_AS(deserialiseText<testing::SimpleTuple>("   first: 1", TextFormat::Tree), TextException);
        REQUIRE_THROWS_AS(deserialiseText<testing::SimpleTuple>("42", TextFormat::Tree), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::monostate>("42", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::monostate>(R"("hello")", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::monostate>(R"("unterminated)", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::monostate>(": 1", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::monostate>("a:1", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<testing::SimpleTuple>("", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::vector<int>>("", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::vector<int>>("{}", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<std::vector<int>>("{}", TextFormat::Tree), TextException);
        REQUIRE_THROWS_AS(deserialiseText<int>("- 1", TextFormat::Indented), TextException);
        REQUIRE_THROWS_AS(deserialiseText<int>("├─ 1", TextFormat::Tree), TextException);

        // Quoted key missing colon / bad char after quote (tested as second field so beginComposite accepts the valid first field)
        for (std::string_view const badKeyLine : {"a: 1\n\"first\"", "a: 1\n\"first\"x"})
        {
            std::istringstream iss{std::string{badKeyLine}};
            TextReader reader{iss, TextFormat::Indented};
            reader.beginComposite();
            reader.beginValue("a");
            REQUIRE(reader.read<int>() == 1);
            reader.endValue();
            REQUIRE_THROWS_AS(reader.beginValue("first"), TextException);
        }

        // Direct API misuse and edge cases
        {
            std::istringstream iss{"{}"};
            TextReader reader{iss, TextFormat::Indented};
            REQUIRE_THROWS_AS(reader.endComposite(), TextException);
            REQUIRE_THROWS_AS(reader.endSequence(), TextException);
            REQUIRE_THROWS_AS(reader.beginValue("orphan"), TextException);
            reader.beginComposite();
            REQUIRE_THROWS_AS(reader.beginValue("k"), TextException);
            reader.endComposite();
        }
        {
            std::istringstream iss{"[]"};
            TextReader reader{iss, TextFormat::Indented};
            reader.beginSequence();
            REQUIRE_THROWS_AS(reader.read<int>(), TextException);
        }
        {
            std::istringstream iss{"first: 1"};
            TextReader reader{iss, TextFormat::Indented};
            reader.beginComposite();
            reader.beginValue("first");
            REQUIRE_THROWS_AS(reader.beginComposite(), TextException);
        }
        {
            std::istringstream iss{"first: 1"};
            TextReader reader{iss, TextFormat::Indented};
            reader.beginComposite();
            reader.beginValue("first");
            REQUIRE_THROWS_AS(reader.beginSequence(), TextException);
        }
        {
            std::istringstream iss{"first: 1"};
            TextReader reader{iss, TextFormat::Indented};
            reader.beginComposite();
            reader.beginValue("first");
            REQUIRE(reader.read<int>() == 1);
            REQUIRE_THROWS_AS(reader.beginValue("missing"), TextException);
        }
        {
            std::istringstream iss{"├─ first: 1\nnot_a_branch: 2"};
            TextReader reader{iss, TextFormat::Tree};
            reader.beginComposite();
            reader.beginValue("first");
            REQUIRE(reader.read<int>() == 1);
            REQUIRE_THROWS_AS(reader.beginValue("not_a_branch"), TextException);
        }
        {
            std::istringstream iss{""};
            TextReader compactReader{iss, TextFormat::Compact};
            auto gen = compactReader.readElements<int>([]() { return 0; }, std::nullopt);
            REQUIRE(gen.begin() == gen.end());

            TextReader indentedReader{iss, TextFormat::Indented};
            auto gen2 = indentedReader.readElements<int>([]() { return 0; }, std::nullopt);
            REQUIRE(gen2.begin() == gen2.end());
        }

        // Stream read error (badbit) must throw TextException rather than silently treating as EOF
        {
            struct FailingStreamBuf : std::streambuf
            {
                std::string data = "- 1\n";
                bool delivered = false;

                int_type underflow() override
                {
                    if (!delivered)
                    {
                        delivered = true;
                        setg(data.data(), data.data(), data.data() + data.size());
                        return traits_type::to_int_type(*gptr());
                    }
                    throw std::runtime_error("simulated I/O error");
                }
            };

            FailingStreamBuf buf;
            std::istream failingStream{&buf};
            TextReadSerialiser serialiser{std::in_place, failingStream, TextFormat::Indented};
            REQUIRE_THROWS_AS(serialiser.deserialise<std::vector<int>>(), TextException);
        }
    }
}

} // namespace morpheus::serialisation
