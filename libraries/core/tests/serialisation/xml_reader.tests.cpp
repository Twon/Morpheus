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
    int_type underflow() override
    {
        if (mPos >= mData.size())
            return traits_type::eof();
        return traits_type::to_int_type(mData[mPos]);
    }

    int_type uflow() override
    {
        if (mPos >= mData.size())
            return traits_type::eof();
        return traits_type::to_int_type(mData[mPos++]);
    }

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
                   double)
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

    SECTION("Named and numeric character references")
    {
        REQUIRE(deserialiseXml<std::string>("<root>&amp;&lt;&gt;&quot;&apos;</root>") == "&<>\"'");
        REQUIRE(deserialiseXml<std::string>("<root>&#65;&#x42;&#X43;</root>") == "ABC");
        REQUIRE(deserialiseXml<std::string>("<root>&#xFF;</root>") == std::string(1, '\xFF'));
        REQUIRE(deserialiseXml<std::string>("<root/>") == "");
        REQUIRE(deserialiseXml<std::string>("<root>  preserve spaces  </root>") == "  preserve spaces  ");
        REQUIRE(deserialiseXml<std::byte>("<root>42</root>") == std::byte{42});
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
    }

    SECTION("Invalid entities and attribute values")
    {
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&amp</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&unknown;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#x;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#xyz;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#x100;</root>"), XmlException);
        REQUIRE_THROWS_AS(deserialiseXml<std::string>("<root>&#x1FF;</root>"), XmlException);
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
        try
        {
            auto const compositeScope = makeScopedComposite(reader);
            auto const valueScope = makeScopedValue(reader, "seq");
            auto const seqScope = makeScopedSequence(reader);
            (void)reader.read<int>();
            FAIL("Expected XmlException");
        }
        catch (XmlException const&)
        {
            SUCCEED();
        }

        // Unwinding when a sequence frame is nested inside a composite frame: endComposite() must pop both
        std::istringstream iss2{"<root><seq/></root>"};
        XmlReader reader2{iss2};
        try
        {
            auto const compositeScope = makeScopedComposite(reader2);
            reader2.beginValue("seq");
            (void)reader2.beginSequence();
            throw std::runtime_error("simulated error");
        }
        catch (std::runtime_error const&)
        {
            SUCCEED();
        }
        REQUIRE_THROWS_AS(reader2.endComposite(), XmlException);

        // Unwinding when a composite frame is nested inside a sequence frame: endSequence() must pop both
        std::istringstream iss3{"<root><item/></root>"};
        XmlReader reader3{iss3};
        try
        {
            auto const seqScope = makeScopedSequence(reader3);
            reader3.beginComposite();
            throw std::runtime_error("simulated error");
        }
        catch (std::runtime_error const&)
        {
            SUCCEED();
        }
        REQUIRE_THROWS_AS(reader3.endSequence(), XmlException);
    }

    SECTION("Putback failure on unbuffered stream throws XmlException")
    {
        NoPutbackStreamBuf buf{"<root>1</root>"};
        std::istream stream{&buf};
        XmlReader reader{stream};
        REQUIRE_THROWS_AS(reader.read<int>(), XmlException);
    }
}

} // namespace morpheus::serialisation
