#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"
#include "morpheus/core/serialisation/xml_reader.hpp"
#include "morpheus/serialisation/types/simple_tuple.hpp"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <istream>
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
T deserialiseXml(std::string_view const input, BinaryEncoding const encoding = BinaryEncoding::Base64)
{
    std::istringstream iss{std::string{input}};
    XmlReadSerialiser serialiser{std::in_place, iss, encoding};
    return serialiser.template deserialise<T>();
}

class NoPutbackStreamBuf : public std::streambuf
{
public:
    explicit NoPutbackStreamBuf(std::string data)
        : mData(std::move(data))
    {}

protected:
    int_type underflow() override { return mPos < mData.size() ? traits_type::to_int_type(mData[mPos]) : traits_type::eof(); }

    int_type uflow() override { return mPos < mData.size() ? traits_type::to_int_type(mData[mPos++]) : traits_type::eof(); }

    int_type pbackfail(int_type /*ch*/) override { return traits_type::eof(); }

private:
    std::string mData;
    std::size_t mPos = 0;
};

} // namespace

TEST_CASE("XML reader special member functions and properties", "[morpheus.serialisation.xml_reader.special_member_functions]")
{
    STATIC_REQUIRE(XmlReader::canBeTextual());
    STATIC_REQUIRE(XmlReader::isTextual());
    STATIC_REQUIRE(std::is_constructible_v<XmlReader, std::istream&, BinaryEncoding>);
    STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<XmlReader>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<XmlReader>);
    STATIC_REQUIRE(std::is_move_constructible_v<XmlReader>);
    STATIC_REQUIRE(std::is_move_assignable_v<XmlReader>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<XmlReader>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<XmlReader>);

    std::istringstream iss{"<root>1</root>"};
    XmlReader reader{iss, BinaryEncoding::Hex};
    REQUIRE(reader.binaryEncoding() == BinaryEncoding::Hex);
}

TEMPLATE_TEST_CASE("XML reader can read single native types",
                   "[morpheus.serialisation.xml_reader.native]",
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
                   double,
                   long double)
{
    if constexpr (std::is_integral_v<TestType>)
    {
        using Limits = std::numeric_limits<TestType>;
        REQUIRE(deserialiseXml<TestType>(conf::fmt::format("<root>{}</root>", Limits::min())) == Limits::min());
        REQUIRE(deserialiseXml<TestType>(conf::fmt::format("<root>{}</root>", Limits::lowest())) == Limits::lowest());
        REQUIRE(deserialiseXml<TestType>(conf::fmt::format("<root>{}</root>", Limits::max())) == Limits::max());
    }
    else if constexpr (std::is_floating_point_v<TestType>)
    {
        REQUIRE(deserialiseXml<TestType>("<root>0</root>") == TestType(0));
        REQUIRE(deserialiseXml<TestType>("<root>-0</root>") == TestType(0));
        REQUIRE(deserialiseXml<TestType>("<root>2.75</root>") == TestType(2.75));
        REQUIRE(deserialiseXml<TestType>("<root>-2.75</root>") == TestType(-2.75));
        auto const posInf = deserialiseXml<TestType>("<root>Infinity</root>");
        auto const negInf = deserialiseXml<TestType>("<root>-Infinity</root>");
        REQUIRE((std::isinf(posInf) && posInf > TestType(0)));
        REQUIRE((std::isinf(negInf) && negInf < TestType(0)));
        REQUIRE(std::isnan(deserialiseXml<TestType>("<root>NaN</root>")));
    }
}

TEST_CASE("XML reader parses prolog, comments, attributes, entities, and self-closing tags", "[morpheus.serialisation.xml_reader.features]")
{
    SECTION("XML declaration, comments, whitespace, and single-quoted attributes")
    {
        std::string_view const input = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                                       "<!-- top comment -->\n"
                                       "  <root attr='ignored'>\n"
                                       "    <!-- item 1 -->\n"
                                       "    <item>\n"
                                       "      <first>1</first>\n"
                                       "      <second>true</second>\n"
                                       "      <data>AQID</data>\n"
                                       "    </item>\n"
                                       "  </root>\n";
        auto const result = deserialiseXml<std::vector<testing::SimpleTuple>>(input);
        REQUIRE(result.size() == 1);
        REQUIRE(result[0] == testing::SimpleTuple{
                                 1, true, {std::byte{1}, std::byte{2}, std::byte{3}}
        });

        // Processing instruction containing '>' not preceded by '?'
        REQUIRE(deserialiseXml<int>(R"(<?xml version="1.0" attr=">"?> <root>42</root>)") == 42);
    }

    SECTION("Named and numeric character references, line endings, BOM, CDATA, comments, and attribute normalisation")
    {
        REQUIRE(deserialiseXml<std::string>("<root>&amp;&lt;&gt;&quot;&apos;</root>") == "&<>\"'");
        REQUIRE(deserialiseXml<std::string>("<root>&#65;&#x42;&#X43;&#x09;&#x0A;&#x0D;&#x20;</root>") == "ABC\t\n\r ");
        REQUIRE(deserialiseXml<std::string>("<root>&#xE9;&#xFF;&#x7FF;&#x2603;&#xD7FF;&#xE000;&#xFFFD;&#x10000;&#x1F600;&#x10FFFF;</root>") ==
                "\xC3\xA9\xC3\xBF\xDF\xBF\xE2\x98\x83\xED\x9F\xBF\xEE\x80\x80\xEF\xBF\xBD\xF0\x90\x80\x80\xF0\x9F\x98\x80\xF4\x8F\xBF\xBF");
        REQUIRE(deserialiseXml<std::string>("<root/>") == "");
        REQUIRE(deserialiseXml<std::string>("<root>  preserve spaces  </root>") == "  preserve spaces  ");
        REQUIRE(deserialiseXml<std::byte>("<root>42</root>") == std::byte{42});

        // Optional UTF-8 BOM at document start
        REQUIRE(deserialiseXml<int>("\xEF\xBB\xBF<root>42</root>") == 42);

        // Literal CRLF and CR normalisation vs explicit &#x0D;
        REQUIRE(deserialiseXml<std::string>("<root>a\r\nb\rc&#x0D;d</root>") == "a\nb\nc\rd");

        // Mixed comments, PIs, and CDATA inside scalar content
        REQUIRE(deserialiseXml<std::string>("<root>A<!--c-->B<?pi?>C<![CDATA[<&>\r\nD]]></root>") == "ABC<&>\nD");
        REQUIRE(deserialiseXml<std::string>("<root><!--c-->  </root>") == "  ");

        // Valid XML 1.0 tag names including boundary ASCII chars ('A','Z','z','0','9', 0x80), namespace prefix, and Unicode
        REQUIRE(deserialiseXml<int>("<A>1</A>") == 1);
        REQUIRE(deserialiseXml<int>("<Z>2</Z>") == 2);
        REQUIRE(deserialiseXml<int>("<z>3</z>") == 3);
        REQUIRE(deserialiseXml<int>("<a0>4</a0>") == 4);
        REQUIRE(deserialiseXml<int>("<a9>5</a9>") == 5);
        REQUIRE(deserialiseXml<int>("<\x80>6</\x80>") == 6);
        REQUIRE(deserialiseXml<int>("<ns:tag>7</ns:tag>") == 7);
        REQUIRE(deserialiseXml<int>("<caf\xC3\xA9>8</caf\xC3\xA9>") == 8); // codespell:ignore caf

        // Attribute whitespace normalisation vs explicit references
        {
            std::istringstream iss{"<root><entry key=\"a\tb\r\nc\rd\ne\">1</entry><entry key=\"x&#x09;y&#x0A;z\">2</entry></root>"};
            XmlReader reader{iss};
            reader.beginComposite();
            reader.beginValue("a b c d e");
            REQUIRE(reader.read<int>() == 1);
            reader.endValue();
            reader.beginValue("x\ty\nz");
            REQUIRE(reader.read<int>() == 2);
            reader.endValue();
            reader.endComposite();
        }
    }

    SECTION("Character integer types")
    {
        {
            std::istringstream iss{"<root>0</root>"};
            XmlReader reader{iss};
            REQUIRE(reader.read<char16_t>() == std::numeric_limits<char16_t>::min());
        }
        {
            std::istringstream iss{"<root>65535</root>"};
            XmlReader reader{iss};
            REQUIRE(reader.read<char16_t>() == std::numeric_limits<char16_t>::max());
        }
        {
            std::istringstream iss{"<root>66</root>"};
            XmlReader reader{iss};
            REQUIRE(reader.read<char32_t>() == char32_t{66});
        }
        {
            auto const minXml = conf::fmt::format("<root>{}</root>", static_cast<std::int64_t>(std::numeric_limits<wchar_t>::min()));
            std::istringstream iss{minXml};
            XmlReader reader{iss};
            REQUIRE(reader.read<wchar_t>() == std::numeric_limits<wchar_t>::min());
        }
        {
            auto const maxXml = conf::fmt::format("<root>{}</root>", static_cast<std::int64_t>(std::numeric_limits<wchar_t>::max()));
            std::istringstream iss{maxXml};
            XmlReader reader{iss};
            REQUIRE(reader.read<wchar_t>() == std::numeric_limits<wchar_t>::max());
        }
        {
            std::istringstream iss{"<root>-1</root>"};
            XmlReader reader{iss};
            REQUIRE_THROWS_AS(reader.read<char16_t>(), XmlException);
        }
        {
            std::istringstream iss{"<root>65536</root>"};
            XmlReader reader{iss};
            REQUIRE_THROWS_AS(reader.read<char16_t>(), XmlException);
        }
    }

    SECTION("Self-closing composite, sequence, and non-self-closing nil")
    {
        std::istringstream iss1{"<root/>"};
        XmlReader r1{iss1};
        r1.beginComposite();
        REQUIRE_THROWS_AS(r1.beginValue("missing"), XmlException);
        r1.endComposite();

        std::istringstream iss2{"<root/>"};
        XmlReader r2{iss2};
        (void)r2.beginSequence();
        for ([[maybe_unused]] auto const v : r2.readElements<int>([&r2] { return r2.read<int>(); }, std::nullopt))
            FAIL("Empty self-closing sequence should yield no elements");
        r2.endSequence();

        REQUIRE(deserialiseXml<std::optional<int>>(R"(<root nil="true"></root>)") == std::nullopt);
        REQUIRE(deserialiseXml<std::optional<int>>(R"(<root nil="false">99</root>)") == 99);
    }

    SECTION("readElements with explicit size")
    {
        std::istringstream iss{"<root><item>10</item><item>20</item></root>"};
        XmlReader reader{iss};
        (void)reader.beginSequence();
        std::vector<int> values;
        for (auto const v : reader.readElements<int>([&reader] { return reader.read<int>(); }, std::size_t{2}))
            values.push_back(v);
        reader.endSequence();
        REQUIRE(values == std::vector<int>{10, 20});
    }
}

TEST_CASE("XML reader error handling and exception unwinding", "[morpheus.serialisation.xml_reader.errors]")
{
    SECTION("Malformed XML syntax")
    {
        REQUIRE_THROWS_AS(deserialiseXml<int>(""), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("plain text"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<>1</>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<root>1</root"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<root>1</other>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<root>1<nested/></root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<root>1"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<root"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<root /x>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<root =\"1\">"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<root attr \"1\">"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<root attr=1>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<root attr=\"unterminated>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<?xml unterminated"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<!DOCTYPE html><root>1</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<!-- unterminated"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("\xEF\x00<root>1</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<1>42</1>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<[>1</[>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<a;>1</a;>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<-a>1</-a>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<a!b>1</a!b>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>(R"(<root a="1"b="2">1</root>)"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>(R"(<root nil="true" nil="false">5</root>)"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root><![BAD]]></root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root><![CDATA[unterminated"), XmlException);
    }

    SECTION("Invalid entities and attribute values")
    {
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&amp</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&unknown;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#x;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#xyz;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#x00;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#x08;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#x0B;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#x1F;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#xD800;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#xDFFF;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#xFFFE;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#x110000;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::optional<int>>(R"(<root nil="maybe"/>)"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::optional<int>>(R"(<root nil="true" some="0"/>)"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::optional<int>>(R"(<root nil="true" some="abc"/>)"), XmlException);
    }

    SECTION("Type conversion and binary decode errors")
    {
        REQUIRE_THROWS_AS(deserialiseXml<bool>("<root>yes</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<root>abc</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("<root>12abc</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<float>("<root>not_a_float</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<double>("<root>not_a_double</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<long double>("<root>not_a_long_double</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::vector<std::byte>>("<root>%%%invalid%%%</root>", BinaryEncoding::Base64), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::vector<std::byte>>("<root>ZZ</root>", BinaryEncoding::Hex), XmlException);
    }

    SECTION("Structural and key mismatches")
    {
        REQUIRE_THROWS_AS(deserialiseXml<int>(R"(<root nil="true"/>)"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<testing::SimpleTuple>(R"(<root nil="true"/>)"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::vector<int>>(R"(<root nil="true"/>)"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::vector<int>>("<root><wrong>1</wrong></root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<testing::SimpleTuple>("<root><wrong>1</wrong></root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<int>("</root>"), XmlException);

        std::istringstream iss{"<root><a>1</a></root>"};
        XmlReader reader{iss};
        auto emptyGen = reader.readElements<int>([] { return 0; }, std::nullopt);
        REQUIRE(emptyGen.begin() == emptyGen.end());
        REQUIRE_THROWS_AS(reader.endComposite(), XmlException);
        REQUIRE_THROWS_AS(reader.endSequence(), XmlException);
        REQUIRE_THROWS_AS(reader.beginValue("a"), XmlException);

        reader.beginComposite();
        REQUIRE_THROWS_AS(reader.endSequence(), XmlException);
        REQUIRE_THROWS_AS(reader.read<int>(), XmlException);
        reader.beginValue("a");
        REQUIRE(reader.read<int>() == 1);
        reader.endValue();
        reader.endComposite();
    }

    SECTION("Unwind safety in endComposite and endSequence during stack unwinding")
    {
        std::istringstream iss{"<root><seq><item>not_an_int</item></seq></root>"};
        XmlReader reader{iss};
        REQUIRE_THROWS_AS(
            [&]()
            {
                auto const compositeScope = makeScopedComposite(reader);
                auto const valueScope = makeScopedValue(reader, "seq");
                auto const seqScope = makeScopedSequence(reader);
                (void)reader.read<int>();
            }(),
            XmlException);

        // Unwinding when a sequence frame is nested inside a composite frame: endComposite() must pop both
        std::istringstream iss2{"<root><seq/></root>"};
        XmlReader reader2{iss2};
        REQUIRE_THROWS_AS(
            [&]()
            {
                auto const compositeScope = makeScopedComposite(reader2);
                reader2.beginValue("seq");
                (void)reader2.beginSequence();
                throw std::runtime_error("simulated error");
            }(),
            std::runtime_error);
        REQUIRE_THROWS_AS(reader2.endComposite(), XmlException);

        // Unwinding when a composite frame is nested inside a sequence frame: endSequence() must pop both
        std::istringstream iss3{"<root><item/></root>"};
        XmlReader reader3{iss3};
        REQUIRE_THROWS_AS(
            [&]()
            {
                auto const seqScope = makeScopedSequence(reader3);
                reader3.beginComposite();
                throw std::runtime_error("simulated error");
            }(),
            std::runtime_error);
        REQUIRE_THROWS_AS(reader3.endSequence(), XmlException);
    }

    SECTION("Putback failure on unbuffered stream throws XmlException")
    {
        NoPutbackStreamBuf buf{"<root>1</root>"};
        std::istream stream{&buf};
        XmlReader reader{stream};
        REQUIRE_THROWS_AS(reader.read<int>(), XmlException);

        NoPutbackStreamBuf commentBuf{"<root><!--c-->1</root>"};
        std::istream commentStream{&commentBuf};
        XmlReader commentReader{commentStream};
        REQUIRE_THROWS_AS(commentReader.read<int>(), XmlException);

        NoPutbackStreamBuf emptyBuf{""};
        std::istream emptyStream{&emptyBuf};
        XmlReader emptyReader{emptyStream};
        REQUIRE_THROWS_AS(emptyReader.read<int>(), XmlException);
    }
}

} // namespace morpheus::serialisation
