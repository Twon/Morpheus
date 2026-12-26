#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"
#include "morpheus/core/serialisation/yaml_reader.hpp"
#include "morpheus/serialisation/types/simple_tuple.hpp"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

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
T deserialiseYaml(std::string_view const input, BinaryEncoding const encoding = BinaryEncoding::Base64)
{
    std::istringstream iss{std::string{input}};
    YamlReadSerialiser serialiser{std::in_place, iss, encoding};
    return serialiser.template deserialise<T>();
}

class FailingInputBuffer : public std::streambuf
{
protected:
    int_type underflow() override { throw std::ios_base::failure("read failure"); }
};

} // namespace

TEST_CASE("YAML reader special member functions", "[morpheus.serialisation.yaml_reader.special_member_functions]")
{
    STATIC_REQUIRE(std::is_constructible_v<YamlReader, std::istream&, BinaryEncoding>);
    STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<YamlReader>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<YamlReader>);
    STATIC_REQUIRE(std::is_move_constructible_v<YamlReader>);
    STATIC_REQUIRE(std::is_move_assignable_v<YamlReader>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<YamlReader>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<YamlReader>);

    std::istringstream iss{"42"};
    YamlReader r1{iss, BinaryEncoding::Hex};
    REQUIRE(r1.binaryEncoding() == BinaryEncoding::Hex);
    REQUIRE(YamlReader::canBeTextual());
    REQUIRE(YamlReader::isTextual());
    YamlReader r2{std::move(r1)};
    REQUIRE(r2.read<int>() == 42);
}

TEMPLATE_TEST_CASE("YAML reader can read single native types",
                   "[morpheus.serialisation.yaml_reader.native]",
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
    if constexpr (std::is_integral_v<TestType>)
    {
        using Limits = std::numeric_limits<TestType>;
        REQUIRE(deserialiseYaml<TestType>(conf::fmt::format("{}", Limits::min())) == Limits::min());
        REQUIRE(deserialiseYaml<TestType>(conf::fmt::format("{}", Limits::lowest())) == Limits::lowest());
        REQUIRE(deserialiseYaml<TestType>(conf::fmt::format("{}", Limits::max())) == Limits::max());
    }
    else if constexpr (std::is_floating_point_v<TestType>)
    {
        REQUIRE(deserialiseYaml<TestType>("0") == TestType(0));
        REQUIRE(deserialiseYaml<TestType>("-0.0") == TestType(0));
        REQUIRE(deserialiseYaml<TestType>("+2.75") == TestType(2.75));
        REQUIRE(deserialiseYaml<TestType>("-2.75") == TestType(-2.75));
        for (auto const* const posInfTok : {".inf", ".Inf", ".INF", "+.inf", "+.Inf", "+.INF"})
        {
            auto const posInf = deserialiseYaml<TestType>(posInfTok);
            REQUIRE((std::isinf(posInf) && posInf > TestType(0)));
        }
        for (auto const* const negInfTok : {"-.inf", "-.Inf", "-.INF"})
        {
            auto const negInf = deserialiseYaml<TestType>(negInfTok);
            REQUIRE((std::isinf(negInf) && negInf < TestType(0)));
        }
        for (auto const* const nanTok : {".nan", ".NaN", ".NAN"})
            REQUIRE(std::isnan(deserialiseYaml<TestType>(nanTok)));
    }
}

TEST_CASE("YAML reader parses YAML 1.2 Core Schema features", "[morpheus.serialisation.yaml_reader.yaml12]")
{
    SECTION("Booleans, hex/octal/plus ints, and std::byte")
    {
        for (auto const* const t : {"true", "True", "TRUE"})
            REQUIRE(deserialiseYaml<bool>(t) == true);
        for (auto const* const f : {"false", "False", "FALSE"})
            REQUIRE(deserialiseYaml<bool>(f) == false);

        REQUIRE(deserialiseYaml<std::int32_t>("+42") == 42);
        REQUIRE(deserialiseYaml<std::uint32_t>("0x2A") == 42U);
        REQUIRE(deserialiseYaml<std::uint32_t>("0o52") == 42U);
        REQUIRE(deserialiseYaml<std::byte>("255") == std::byte{0xFF});
    }

    SECTION("Double-quoted, single-quoted, and plain strings")
    {
        REQUIRE(deserialiseYaml<std::string>(R"("a\"b\\c\/d\be\ff\ng\rh\ti\0j\x41\u0042\u00E9\u2603")") ==
                std::string("a\"b\\c/d\be\ff\ng\rh\ti\0jAB\xC3\xA9\xE2\x98\x83", 26));
        REQUIRE(deserialiseYaml<std::string>("'it''s a ''test'''") == "it's a 'test'");
        REQUIRE(deserialiseYaml<std::string>("Morpheus Engine") == "Morpheus Engine");
        REQUIRE(deserialiseYaml<std::string>(R"("null")") == "null");
        REQUIRE(deserialiseYaml<std::string>(R"("123")") == "123");
        REQUIRE(deserialiseYaml<std::string>("'true'") == "true");
    }

    SECTION("Document markers, comments, and CRLF")
    {
        std::string_view const input = "# Leading comment\r\n"
                                       "---\r\n"
                                       "first: 7 # inline comment\r\n"
                                       "second: True # another comment\r\n"
                                       "data: \"AQID\" # hash # inside comment\r\n"
                                       "...\r\n"
                                       "# Trailing ignored content after document end\r\n";
        auto const val = deserialiseYaml<testing::SimpleTuple>(input);
        REQUIRE(val.first == 7);
        REQUIRE(val.second == true);
        REQUIRE(val.data == std::vector<std::byte>{std::byte{1}, std::byte{2}, std::byte{3}});
    }

    SECTION("Hash inside quoted strings is preserved")
    {
        REQUIRE(deserialiseYaml<std::string>(R"("a # b" # real comment)") == "a # b");
        REQUIRE(deserialiseYaml<std::string>("'a # b' # real comment") == "a # b");
    }

    SECTION("Block and compact sequence-of-mappings and same-indent sequence under key")
    {
        std::vector<testing::SimpleTuple> const expected{
            {1,  true,    {std::byte{1}, std::byte{2}, std::byte{3}}},
            {2, false, {std::byte{10}, std::byte{20}, std::byte{30}}}
        };

        std::string_view const compactSeq = "- first: 1\n"
                                            "  second: true\n"
                                            "  data: \"AQID\"\n"
                                            "- first: 2\n"
                                            "  second: false\n"
                                            "  data: \"ChQe\"\n";
        REQUIRE(deserialiseYaml<std::vector<testing::SimpleTuple>>(compactSeq) == expected);

        std::string_view const sameIndent = "items:\n"
                                            "- 10\n"
                                            "- 20\n";
        std::istringstream iss{std::string{sameIndent}};
        YamlReader reader{iss};
        reader.beginComposite();
        reader.beginValue("items");
        auto const size = reader.beginSequence();
        REQUIRE(size == 2U);
        std::vector<int> vals;
        for (int v : reader.readElements<int>([&]() { return reader.read<int>(); }, std::nullopt))
            vals.push_back(v);
        reader.endSequence();
        reader.endValue();
        reader.endComposite();
        REQUIRE(vals == std::vector<int>{10, 20});
    }

    SECTION("Flow mappings and flow sequences")
    {
        std::string_view const flowInput = R"([{"first": 1, 'second': true, data: "AQID"}, {first: 2, second: false, data: 'ChQe'}])";
        auto const items = deserialiseYaml<std::vector<testing::SimpleTuple>>(flowInput);
        REQUIRE(items.size() == 2U);
        REQUIRE(items[0].first == 1);
        REQUIRE(items[1].first == 2);

        REQUIRE(deserialiseYaml<std::vector<int>>("[]").empty());
        std::istringstream emptyMap{"{}"};
        YamlReader mapReader{emptyMap};
        mapReader.beginComposite();
        mapReader.endComposite();

        // Flow mapping with empty (null) value
        std::istringstream flowNull{"{a: , b: ~}"};
        YamlReader fnReader{flowNull};
        fnReader.beginComposite();
        fnReader.beginValue("a");
        REQUIRE(fnReader.beginNullable() == true);
        fnReader.endNullable();
        fnReader.endValue();
        fnReader.beginValue("b");
        REQUIRE(fnReader.beginNullable() == true);
        fnReader.endNullable();
        fnReader.endValue();
        fnReader.endComposite();
    }

    SECTION("All YAML 1.2 null forms and empty block values")
    {
        for (auto const* const nullTok : {"null", "Null", "NULL", "~"})
            REQUIRE(deserialiseYaml<std::optional<int>>(nullTok) == std::nullopt);

        std::istringstream emptyBlockVal{"a:\nb: 5\n"};
        YamlReader reader{emptyBlockVal};
        reader.beginComposite();
        reader.beginValue("a");
        REQUIRE(reader.beginNullable() == true);
        reader.endNullable();
        reader.endValue();
        reader.beginValue("b");
        REQUIRE(reader.beginNullable() == false);
        REQUIRE(reader.read<int>() == 5);
        reader.endNullable();
        reader.endValue();
        reader.endComposite();

        std::istringstream emptySeqItem{"-\n- 3\n"};
        YamlReader seqReader{emptySeqItem};
        REQUIRE(seqReader.beginSequence() == 2U);
        REQUIRE(seqReader.beginNullable() == true);
        seqReader.endNullable();
        REQUIRE(seqReader.beginNullable() == false);
        REQUIRE(seqReader.read<int>() == 3);
        seqReader.endNullable();
        seqReader.endSequence();

        std::istringstream inlineEmptyMap{"- a:\n  b: 4\n- c: [1, 2]\n- d:\n    x: 9\n"};
        YamlReader imReader{inlineEmptyMap};
        REQUIRE(imReader.beginSequence() == 3U);
        imReader.beginComposite();
        imReader.beginValue("a");
        REQUIRE(imReader.beginNullable() == true);
        imReader.endNullable();
        imReader.endValue();
        imReader.beginValue("b");
        REQUIRE(imReader.read<int>() == 4);
        imReader.endValue();
        imReader.endComposite();
        imReader.beginComposite();
        imReader.beginValue("c");
        REQUIRE(imReader.beginSequence() == 2U);
        REQUIRE(imReader.read<int>() == 1);
        REQUIRE(imReader.read<int>() == 2);
        imReader.endSequence();
        imReader.endValue();
        imReader.endComposite();
        imReader.beginComposite();
        imReader.beginValue("d");
        imReader.beginComposite();
        imReader.beginValue("x");
        REQUIRE(imReader.read<int>() == 9);
        imReader.endValue();
        imReader.endComposite();
        imReader.endValue();
        imReader.endComposite();
        imReader.endSequence();
    }

    SECTION("Quoted keys in block mappings")
    {
        std::istringstream iss{"\"a: b\": 1\n'c''d': 2\n"};
        YamlReader reader{iss};
        reader.beginComposite();
        reader.beginValue("a: b");
        REQUIRE(reader.read<int>() == 1);
        reader.endValue();
        reader.beginValue("c'd");
        REQUIRE(reader.read<int>() == 2);
        reader.endValue();
        reader.endComposite();
    }
}

TEST_CASE("YAML reader reports syntax, type, and state errors", "[morpheus.serialisation.yaml_reader.errors]")
{
    SECTION("Empty, bad, tab-indented, and trailing streams")
    {
        REQUIRE_THROWS_AS(deserialiseYaml<int>(""), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>("# only comment\n"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>("\t42"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>("42\n99"), YamlException);

        std::istringstream badStream;
        badStream.setstate(std::ios::badbit);
        YamlReader badReader{badStream};
        REQUIRE_THROWS_AS(badReader.read<int>(), YamlException);
    }

    SECTION("Type mismatches")
    {
        REQUIRE_THROWS_AS(deserialiseYaml<bool>("notabool"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<bool>(R"("true")"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<bool>("null"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>("notanint"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>("99999999999999999999999"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>(R"("42")"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<float>("notafloat"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<double>("notafloat"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("true"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("false"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("123"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("0x10"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("0o10"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("+10"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("18446744073709551615"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("3.14"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>(".inf"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("null"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("{}"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::vector<std::byte>>(R"("!!!invalid!!!")"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::vector<int>>("42"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("42"), YamlException);
    }

    SECTION("String, key, tag, and flow syntax errors")
    {
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>(R"("unterminated)"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>(R"("trailing\)"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>(R"("\q")"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>(R"("\x1")"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>(R"("\xZZ")"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>(R"("\u12")"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>(R"("\uZZZZ")"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>(R"("ok" extra)"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("'unterminated"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("'ok' extra"), YamlException);

        REQUIRE_THROWS_AS(deserialiseYaml<std::optional<int>>("!some:1"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::optional<int>>("!some:0 null"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::optional<int>>("!some:abc null"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::optional<int>>("!some:1 42"), YamlException);

        REQUIRE_THROWS_AS(deserialiseYaml<std::vector<int>>("[1, 2"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::vector<int>>("[1 2]"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::vector<int>>("[1,]"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::vector<int>>("[] extra"), YamlException);

        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("{a: 1"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("{a 1}"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("{: 1}"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("{a: 1 b: 2}"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("{a: 1, a: 2}"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("a: 1\na: 2\n"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("a: 1\nnot_a_mapping\n"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>(": 1\n"), YamlException);
    }

    SECTION("Reader state misuse and exception unwinding")
    {
        std::istringstream iss1{"a: 1\n"};
        YamlReader r1{iss1};
        REQUIRE_THROWS_AS(r1.endComposite(), YamlException);
        REQUIRE_THROWS_AS(r1.endSequence(), YamlException);
        REQUIRE_THROWS_AS(r1.beginValue("a"), YamlException);
        r1.beginComposite();
        REQUIRE_THROWS_AS(r1.beginValue("missing"), YamlException);
        REQUIRE_THROWS_AS(r1.endSequence(), YamlException);
        r1.endComposite();

        std::istringstream iss2{"[1, 2]"};
        YamlReader r2{iss2};
        (void)r2.beginSequence();
        REQUIRE_THROWS_AS(r2.endSequence(), YamlException);
        REQUIRE(r2.read<int>() == 1);
        REQUIRE(r2.read<int>() == 2);
        REQUIRE_THROWS_AS(r2.read<int>(), YamlException);
        r2.endSequence();
        REQUIRE_THROWS_AS(r2.read<int>(), YamlException);

        std::istringstream iss3{"a: [1, 2]\n"};
        YamlReader r3{iss3};
        struct UnwindGuard
        {
            YamlReader& r;
            ~UnwindGuard() { r.endComposite(); }
        };
        REQUIRE_THROWS_AS(
            [&]()
            {
                r3.beginComposite();
                UnwindGuard guard{r3};
                r3.beginValue("a");
                (void)r3.beginSequence();
                throw std::runtime_error("boom");
            }(),
            std::runtime_error);
    }
}

} // namespace morpheus::serialisation
