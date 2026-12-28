#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"
#include "morpheus/core/serialisation/yaml_reader.hpp"
#include "morpheus/serialisation/types/simple_tuple.hpp"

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

    std::istringstream iss1{"42"};
    std::istringstream iss2{"99"};
    YamlReader r1{iss1, BinaryEncoding::Hex};
    REQUIRE(r1.binaryEncoding() == BinaryEncoding::Hex);
    REQUIRE(YamlReader::canBeTextual());
    REQUIRE(YamlReader::isTextual());
    YamlReader r2{std::move(r1)};
    REQUIRE(r2.read<int>() == 42);

    YamlReader r3{iss2};
    r2 = std::move(r3);
    REQUIRE(r2.read<int>() == 99);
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

    SECTION("Double-quoted, single-quoted, and plain strings with hex and UTF-8 boundaries")
    {
        REQUIRE(deserialiseYaml<std::string>(R"("a\"b\\c\/d\be\ff\ng\rh\ti\0j\x41\u0042\u00E9\u2603")") ==
                std::string("a\"b\\c/d\be\ff\ng\rh\ti\0jAB\xC3\xA9\xE2\x98\x83", 26));
        // Hex digit boundaries: 0, 9, A, F, a, f (including hi==0 and lo==0)
        REQUIRE(deserialiseYaml<std::string>(R"("\x00\x10\x09\x90\xA0\x0F\xa0\x0f\xAF\xaf")") ==
                std::string("\x00\x10\x09\xC2\x90\xC2\xA0\x0F\xC2\xA0\x0f\xC2\xAF\xC2\xAF", 15));
        // UTF-8 codepoint boundaries: 0x7F (1-byte), 0x80 & 0x7FF (2-byte), 0x800 & 0xFFFF (3-byte)
        REQUIRE(deserialiseYaml<std::string>(R"("\u007F\u0080\u07FF\u0800\uFFFF")") == "\x7F\xC2\x80\xDF\xBF\xE0\xA0\x80\xEF\xBF\xBF");
        REQUIRE(deserialiseYaml<std::string>("'it''s a ''test'''") == "it's a 'test'");
        REQUIRE(deserialiseYaml<std::string>("Morpheus Engine") == "Morpheus Engine");
        REQUIRE(deserialiseYaml<std::string>("http://example.com") == "http://example.com");
        REQUIRE(deserialiseYaml<std::string>("+") == "+");
        REQUIRE(deserialiseYaml<std::string>("+-1") == "+-1");
        REQUIRE(deserialiseYaml<std::string>(R"("null")") == "null");
        REQUIRE(deserialiseYaml<std::string>(R"("123")") == "123");
        REQUIRE(deserialiseYaml<std::string>("'true'") == "true");
    }

    SECTION("Document markers, comments, and CRLF")
    {
        std::string_view const input = "# Leading comment\r\n"
                                       "---\r\n"
                                       "first: 7 # inline comment\r\n"
                                       "second: True\t# tab-preceded comment\r\n"
                                       "data: \"AQID\" # hash # inside comment\r\n"
                                       "...\r\n"
                                       "# Trailing ignored content after document end\r\n";
        auto const val = deserialiseYaml<testing::SimpleTuple>(input);
        REQUIRE(val.first == 7);
        REQUIRE(val.second == true);
        REQUIRE(val.data == std::vector<std::byte>{std::byte{1}, std::byte{2}, std::byte{3}});
    }

    SECTION("Hash inside quoted strings and unspaced plain tokens is preserved")
    {
        REQUIRE(deserialiseYaml<std::string>(R"("a\" # b" # real comment)") == R"(a" # b)");
        REQUIRE(deserialiseYaml<std::string>("'a'' # b' # real comment") == "a' # b");
        REQUIRE(deserialiseYaml<std::string>("foo#bar # real comment") == "foo#bar");
        REQUIRE(deserialiseYaml<std::string>("'it''s' # comment") == "it's");
        REQUIRE(deserialiseYaml<std::string>("'a''' # comment") == "a'");
        REQUIRE(deserialiseYaml<std::string>("a #b") == "a");
        REQUIRE(deserialiseYaml<std::string>("inf") == "inf");
        REQUIRE(deserialiseYaml<std::string>("0xZZ") == "0xZZ");
        REQUIRE(deserialiseYaml<std::string>("0o88") == "0o88");
    }

    SECTION("Block, compact, extra-space, and flow-in-block sequences")
    {
        std::vector<testing::SimpleTuple> const expected{
            {1,  true,    {std::byte{1}, std::byte{2}, std::byte{3}}},
            {2, false, {std::byte{10}, std::byte{20}, std::byte{30}}}
        };

        std::string_view const compactSeq = "-   first: 1\n"
                                            "    second: true\n"
                                            "    data: \"AQID\"\n"
                                            "- first: 2\n"
                                            "  second: false\n"
                                            "  data: \"ChQe\"\n";
        REQUIRE(deserialiseYaml<std::vector<testing::SimpleTuple>>(compactSeq) == expected);

        std::string_view const flowInBlock = "- [1, 2]\n"
                                             "- [3, 4]\n";
        REQUIRE(deserialiseYaml<std::vector<std::vector<int>>>(flowInBlock) == std::vector<std::vector<int>>{
                                                                                   {1, 2},
                                                                                   {3, 4}
        });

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

        // Calling readElements with std::nullopt outside a sequence yields 0 elements.
        std::vector<int> emptyVals;
        for (int v : reader.readElements<int>([&]() { return reader.read<int>(); }, std::nullopt))
            emptyVals.push_back(v);
        REQUIRE(emptyVals.empty());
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

        // Nested flow containers: [{}] and {a: [1]}
        std::istringstream nestedFlowSeq{"[{}]"};
        YamlReader nfsReader{nestedFlowSeq};
        REQUIRE(nfsReader.beginSequence() == 1U);
        nfsReader.beginComposite();
        nfsReader.endComposite();
        nfsReader.endSequence();

        std::istringstream nestedFlowMap{"{a: [1]}"};
        YamlReader nfmReader{nestedFlowMap};
        nfmReader.beginComposite();
        nfmReader.beginValue("a");
        REQUIRE(nfmReader.beginSequence() == 1U);
        REQUIRE(nfmReader.read<int>() == 1);
        nfmReader.endSequence();
        nfmReader.endValue();
        nfmReader.endComposite();

        // Flow mapping with empty (null) value before "}" and before ","
        {
            std::istringstream flowNullEnd{"{a: }"};
            YamlReader fneReader{flowNullEnd};
            fneReader.beginComposite();
            fneReader.beginValue("a");
            REQUIRE(fneReader.beginNullable() == true);
            fneReader.endNullable();
            fneReader.endValue();
            fneReader.endComposite();
        }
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

    SECTION("Quoted keys with optional spaces or EOL after colon and comma-containing plain values")
    {
        std::istringstream iss{"\"a: b\" : 1\n'c''d'\t: 2\n\"nested_d\":\n  x: 3\n'nested_s':\n  y: 4\ncomma_val: a, b\nflow_map: {z: 5}\n"};
        YamlReader reader{iss};
        reader.beginComposite();
        reader.beginValue("a: b");
        REQUIRE(reader.read<int>() == 1);
        reader.endValue();
        reader.beginValue("c'd");
        REQUIRE(reader.read<int>() == 2);
        reader.endValue();
        reader.beginValue("nested_d");
        reader.beginComposite();
        reader.beginValue("x");
        REQUIRE(reader.read<int>() == 3);
        reader.endValue();
        reader.endComposite();
        reader.endValue();
        reader.beginValue("nested_s");
        reader.beginComposite();
        reader.beginValue("y");
        REQUIRE(reader.read<int>() == 4);
        reader.endValue();
        reader.endComposite();
        reader.endValue();
        reader.beginValue("comma_val");
        REQUIRE(reader.read<std::string>() == "a, b");
        reader.endValue();
        reader.beginValue("flow_map");
        reader.beginComposite();
        reader.beginValue("z");
        REQUIRE(reader.read<int>() == 5);
        reader.endValue();
        reader.endComposite();
        reader.endValue();
        reader.endComposite();

        std::istringstream seqComma{"- k: a, b\n- m: {p: 6}\n"};
        YamlReader scReader{seqComma};
        REQUIRE(scReader.beginSequence() == 2U);
        scReader.beginComposite();
        scReader.beginValue("k");
        REQUIRE(scReader.read<std::string>() == "a, b");
        scReader.endValue();
        scReader.endComposite();
        scReader.beginComposite();
        scReader.beginValue("m");
        scReader.beginComposite();
        scReader.beginValue("p");
        REQUIRE(scReader.read<int>() == 6);
        scReader.endValue();
        scReader.endComposite();
        scReader.endValue();
        scReader.endComposite();
        scReader.endSequence();

        // Quoted scalar followed immediately by ":x" (no space after colon) is NOT a mapping
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>(R"("k":x)"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("'k':x"), YamlException);

        REQUIRE(deserialiseYaml<std::string>("'it''s # kept' # stripped") == "it's # kept");
        REQUIRE(deserialiseYaml<std::string>("it's fine # comment") == "it's fine");
        REQUIRE(deserialiseYaml<std::string>(R"("\xE9")") == "\xC3\xA9");
        REQUIRE(deserialiseYaml<std::string>(R"("\U0001F600")") == "\xF0\x9F\x98\x80");
        REQUIRE(deserialiseYaml<std::string>(R"("\U0010FFFF")") == "\xF4\x8F\xBF\xBF");
        REQUIRE(deserialiseYaml<std::string>(R"("\ \a\e\v\N\_\L\P")") == " \a\x1B\v\xC2\x85\xC2\xA0\xE2\x80\xA8\xE2\x80\xA9");
        REQUIRE(deserialiseYaml<std::string>("0x") == "0x");
        REQUIRE(deserialiseYaml<std::string>("0o") == "0o");
        REQUIRE(deserialiseYaml<std::string>("0x-1") == "0x-1");
        REQUIRE(deserialiseYaml<std::string>("0o8") == "0o8");
        REQUIRE(deserialiseYaml<std::string>(".") == ".");
        REQUIRE(deserialiseYaml<std::string>("1e") == "1e");
        REQUIRE(deserialiseYaml<std::string>("1e+") == "1e+");
        REQUIRE(deserialiseYaml<std::string>("123abc") == "123abc");
        REQUIRE(deserialiseYaml<std::string>("123a4") == "123a4");

        REQUIRE(std::signbit(deserialiseYaml<double>("-0.0")));
        REQUIRE(!std::signbit(deserialiseYaml<double>("0")));
        REQUIRE(deserialiseYaml<long double>("1.5") == 1.5L);
        REQUIRE(std::isnan(deserialiseYaml<long double>(".nan")));
        REQUIRE(std::isinf(deserialiseYaml<long double>(".inf")));

        // Trailing commas in flow sequences and mappings
        REQUIRE(deserialiseYaml<std::vector<int>>("[1,]") == std::vector<int>{1});
        {
            std::istringstream trailMapIss{"{a: 1,}"};
            YamlReader trailMapReader{trailMapIss};
            trailMapReader.beginComposite();
            trailMapReader.beginValue("a");
            REQUIRE(trailMapReader.read<int>() == 1);
            trailMapReader.endValue();
            trailMapReader.endComposite();
        }

        // Multi-line flow collections (root, block mapping value, and sequence item)
        REQUIRE(deserialiseYaml<std::vector<int>>("[\n  1,\n  2,\n]") == std::vector<int>{1, 2});
        {
            std::istringstream mlIss{"flow_map:\n"
                                     "  {\n"
                                     "    a: \"x \\\" ] } y\",\n"
                                     "    b: 'z '' ] } w',\n"
                                     "  }\n"
                                     "inline_map: {\n"
                                     "  k: 7\n"
                                     "}\n"
                                     "seq_flow:\n"
                                     "  - [\n"
                                     "      10,\n"
                                     "      20\n"
                                     "    ]\n"
                                     "  - nested: {\n"
                                     "      v: 30\n"
                                     "    }\n"};
            YamlReader mlReader{mlIss};
            mlReader.beginComposite();
            mlReader.beginValue("flow_map");
            mlReader.beginComposite();
            mlReader.beginValue("a");
            REQUIRE(mlReader.read<std::string>() == "x \" ] } y");
            mlReader.endValue();
            mlReader.beginValue("b");
            REQUIRE(mlReader.read<std::string>() == "z ' ] } w");
            mlReader.endValue();
            mlReader.endComposite();
            mlReader.endValue();
            mlReader.beginValue("inline_map");
            mlReader.beginComposite();
            mlReader.beginValue("k");
            REQUIRE(mlReader.read<int>() == 7);
            mlReader.endValue();
            mlReader.endComposite();
            mlReader.endValue();
            mlReader.beginValue("seq_flow");
            REQUIRE(mlReader.beginSequence() == 2U);
            REQUIRE(mlReader.beginSequence() == 2U);
            REQUIRE(mlReader.read<int>() == 10);
            REQUIRE(mlReader.read<int>() == 20);
            mlReader.endSequence();
            mlReader.beginComposite();
            mlReader.beginValue("nested");
            mlReader.beginComposite();
            mlReader.beginValue("v");
            REQUIRE(mlReader.read<int>() == 30);
            mlReader.endValue();
            mlReader.endComposite();
            mlReader.endValue();
            mlReader.endComposite();
            mlReader.endSequence();
            mlReader.endValue();
            mlReader.endComposite();
        }

        // Indentless sequence inside compact mapping item and compact nested block sequences
        {
            std::istringstream compactIss{"- a:\n  - 1\n  - 2\n  b: 3\n"};
            YamlReader compactReader{compactIss};
            REQUIRE(compactReader.beginSequence() == 1U);
            compactReader.beginComposite();
            compactReader.beginValue("a");
            REQUIRE(compactReader.beginSequence() == 2U);
            REQUIRE(compactReader.read<int>() == 1);
            REQUIRE(compactReader.read<int>() == 2);
            compactReader.endSequence();
            compactReader.endValue();
            compactReader.beginValue("b");
            REQUIRE(compactReader.read<int>() == 3);
            compactReader.endValue();
            compactReader.endComposite();
            compactReader.endSequence();
        }
        {
            std::istringstream nestedSeqIss{"- - 1\n  - 2\n"};
            YamlReader nestedSeqReader{nestedSeqIss};
            REQUIRE(nestedSeqReader.beginSequence() == 1U);
            REQUIRE(nestedSeqReader.beginSequence() == 2U);
            REQUIRE(nestedSeqReader.read<int>() == 1);
            REQUIRE(nestedSeqReader.read<int>() == 2);
            nestedSeqReader.endSequence();
            nestedSeqReader.endSequence();
        }

        // Quoted keys without space before ':' (space only after ':'), escaped '' before comment, and empty flow mapping values
        {
            std::istringstream tightIss{"\"tight_d\": 7\n'tight_s': 8\n'it''s_key': 'it''s # kept' # stripped\nflow_empty: {a:, b:}\n"};
            YamlReader tightReader{tightIss};
            tightReader.beginComposite();
            tightReader.beginValue("tight_d");
            REQUIRE(tightReader.read<int>() == 7);
            tightReader.endValue();
            tightReader.beginValue("tight_s");
            REQUIRE(tightReader.read<int>() == 8);
            tightReader.endValue();
            tightReader.beginValue("it's_key");
            REQUIRE(tightReader.read<std::string>() == "it's # kept");
            tightReader.endValue();
            tightReader.beginValue("flow_empty");
            tightReader.beginComposite();
            tightReader.beginValue("a");
            REQUIRE(tightReader.beginNullable() == true);
            tightReader.endNullable();
            tightReader.endValue();
            tightReader.beginValue("b");
            REQUIRE(tightReader.beginNullable() == true);
            tightReader.endNullable();
            tightReader.endValue();
            tightReader.endComposite();
            tightReader.endValue();
            tightReader.endComposite();
        }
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

        // Nesting depth bounds for both flow and block structures
        {
            std::string deepFlow(65, '[');
            deepFlow.append(65, ']');
            REQUIRE_THROWS_WITH(deserialiseYaml<std::vector<int>>(deepFlow), Catch::Matchers::ContainsSubstring("nesting depth"));
        }
        {
            std::string deepBlock;
            for (std::size_t i = 0; i < 65; ++i)
                deepBlock.append(i * 2, ' ').append("-\n");
            REQUIRE_THROWS_WITH(deserialiseYaml<std::vector<int>>(deepBlock), Catch::Matchers::ContainsSubstring("nesting depth"));
        }
    }

    SECTION("Type mismatches and unary plus/overflow edge cases")
    {
        REQUIRE_THROWS_AS(deserialiseYaml<bool>("notabool"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<bool>(R"("true")"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<bool>("null"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>("notanint"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>("+"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>("+-1"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>("0x"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>("0o"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>("99999999999999999999999"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>(R"("42")"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<float>("notafloat"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<float>("+"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<float>("+-1"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>("0x-1"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<int>("0o-1"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<double>("notafloat"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<double>("1e500"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("true"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("false"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("123"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("0x10"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("0xFFFFFFFFFFFFFFFFF"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("0o10"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("0o7"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("+10"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("18446744073709551615"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("3.14"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("0.09"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>(".5"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("1."), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("1E0"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("1e999"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("1e-999"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>(".inf"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("null"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("{}"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::vector<std::byte>>(R"("!!!invalid!!!")"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::vector<int>>("42"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("42"), YamlException);
    }

    SECTION("String, key, tag, and flow syntax errors")
    {
        using Catch::Matchers::ContainsSubstring;

        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("unterminated)"), ContainsSubstring("Unterminated"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("trailing\)"), ContainsSubstring("Unterminated escape"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\q")"), ContainsSubstring("Unknown escape"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\x1)"), ContainsSubstring("Truncated \\x"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\x12)"), ContainsSubstring("Unterminated double-quoted"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\x0G")"), ContainsSubstring("Invalid \\x"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\xG0")"), ContainsSubstring("Invalid \\x"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\x/0")"), ContainsSubstring("Invalid \\x"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\x:0")"), ContainsSubstring("Invalid \\x"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\x@0")"), ContainsSubstring("Invalid \\x"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\x`0")"), ContainsSubstring("Invalid \\x"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\xg0")"), ContainsSubstring("Invalid \\x"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\u123)"), ContainsSubstring("Truncated \\u"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\u1234)"), ContainsSubstring("Unterminated double-quoted"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\u000G")"), ContainsSubstring("Invalid \\u"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\uD800")"), ContainsSubstring("Invalid Unicode"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\uDFFF")"), ContainsSubstring("Invalid Unicode"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\U00110000")"), ContainsSubstring("Invalid Unicode"));
        REQUIRE_THROWS_WITH(deserialiseYaml<std::string>(R"("\U0001")"), ContainsSubstring("Truncated \\U"));
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>(R"("ok" extra)"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("'unterminated"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::string>("'ok' extra"), YamlException);

        REQUIRE_THROWS_AS(deserialiseYaml<std::optional<int>>("!some:1"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::optional<int>>("!some:0 null"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::optional<int>>("!some:abc null"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::optional<int>>("!some:1 42"), YamlException);

        REQUIRE_THROWS_AS(deserialiseYaml<std::vector<int>>("[1, 2"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::vector<int>>("[1, "), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::vector<std::string>>(R"(["a" "b"])"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::vector<int>>("[\n  1,\n  2"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<std::vector<int>>("[] extra"), YamlException);

        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("{a: 1"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("{a: 1, "), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("{a: "), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("{a 1}"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("{: 1}"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>(R"({a: "1" b: 2})"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("{a: 1, a: 2}"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("a: 1\na: 2\n"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>("a: 1\nnot_a_mapping\n"), YamlException);
        REQUIRE_THROWS_AS(deserialiseYaml<testing::SimpleTuple>(": 1\n"), YamlException);
    }

    SECTION("Reader state misuse and exception unwinding preserves outer composite")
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

        std::istringstream iss3{"inner:\n  items: [1, 2]\nnext: 99\n"};
        YamlReader r3{iss3};
        struct UnwindGuard
        {
            YamlReader& r;
            ~UnwindGuard() { r.endComposite(); }
        };
        r3.beginComposite();
        r3.beginValue("inner");
        REQUIRE_THROWS_AS(
            [&]()
            {
                r3.beginComposite();
                UnwindGuard guard{r3};
                r3.beginValue("items");
                (void)r3.beginSequence();
                throw std::runtime_error("boom");
            }(),
            std::runtime_error);
        r3.endValue();
        // Outer composite must remain intact after inner composite + sequence unwound.
        r3.beginValue("next");
        REQUIRE(r3.read<int>() == 99);
        r3.endValue();
        r3.endComposite();
    }
}

} // namespace morpheus::serialisation
