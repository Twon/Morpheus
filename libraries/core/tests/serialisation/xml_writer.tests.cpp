#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"
#include "morpheus/core/serialisation/xml_writer.hpp"
#include "morpheus/serialisation/types/simple_tuple.hpp"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ostream>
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

template <class T>
std::string serialiseXml(T const& value, BinaryEncoding const encoding = BinaryEncoding::Base64)
{
    std::ostringstream oss;
    XmlWriteSerialiser serialiser{std::in_place, oss, encoding};
    serialiser.serialise(value);
    return oss.str();
}

class LimitedStreamBuf : public std::streambuf
{
public:
    explicit LimitedStreamBuf(std::size_t const maxBytes) noexcept
        : mRemaining(maxBytes)
    {}

protected:
    int_type overflow(int_type const ch) override
    {
        if (mRemaining == 0)
            return traits_type::eof();
        --mRemaining;
        return ch;
    }

    std::streamsize xsputn(char const* /*s*/, std::streamsize const count) override
    {
        auto const allowed = static_cast<std::streamsize>(std::min<std::size_t>(static_cast<std::size_t>(count), mRemaining));
        mRemaining -= static_cast<std::size_t>(allowed);
        return allowed;
    }

private:
    std::size_t mRemaining = 0;
};

} // namespace

TEMPLATE_TEST_CASE("XML writer can write single native types",
                   "[morpheus.serialisation.xml_writer.native]",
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
        REQUIRE(serialiseXml(std::numeric_limits<TestType>::min()) == conf::fmt::format("<root>{}</root>", std::numeric_limits<TestType>::min()));
        REQUIRE(serialiseXml(std::numeric_limits<TestType>::lowest()) == conf::fmt::format("<root>{}</root>", std::numeric_limits<TestType>::lowest()));
        REQUIRE(serialiseXml(std::numeric_limits<TestType>::max()) == conf::fmt::format("<root>{}</root>", std::numeric_limits<TestType>::max()));
    }
    else if constexpr (std::is_floating_point_v<TestType>)
    {
        REQUIRE(serialiseXml(TestType(0)) == "<root>0</root>");
        REQUIRE(serialiseXml(TestType(-0.0)) == "<root>0</root>");
        REQUIRE(serialiseXml(TestType(2.75)) == "<root>2.75</root>");
        REQUIRE(serialiseXml(TestType(-2.75)) == "<root>-2.75</root>");
        REQUIRE(serialiseXml(std::numeric_limits<TestType>::infinity()) == "<root>Infinity</root>");
        REQUIRE(serialiseXml(-std::numeric_limits<TestType>::infinity()) == "<root>-Infinity</root>");
        REQUIRE(serialiseXml(std::numeric_limits<TestType>::quiet_NaN()) == "<root>NaN</root>");
    }
}

TEST_CASE("XML writer formats strings, bytes, and metadata", "[morpheus.serialisation.xml_writer.strings_and_bytes]")
{
    STATIC_REQUIRE(XmlWriter::canBeTextual());
    STATIC_REQUIRE(XmlWriter::isTextual());

    std::ostringstream oss;
    XmlWriter base64Writer{oss};
    REQUIRE(base64Writer.binaryEncoding() == BinaryEncoding::Base64);
    XmlWriter hexWriter{oss, BinaryEncoding::Hex};
    REQUIRE(hexWriter.binaryEncoding() == BinaryEncoding::Hex);

    SECTION("Strings and entity escaping")
    {
        REQUIRE(serialiseXml(std::string("Hello World")) == "<root>Hello World</root>");
        REQUIRE(serialiseXml(std::string("")) == "<root></root>");
        REQUIRE(serialiseXml(std::string("a<b&c>d\"e'f")) == "<root>a&lt;b&amp;c&gt;d&quot;e&apos;f</root>");
        REQUIRE(serialiseXml(std::string("tab\tnewline\ncr\r")) == "<root>tab\tnewline\ncr&#x0D;</root>");
        REQUIRE(serialiseXml(std::string("\x7F", 1)) == "<root>&#x7F;</root>");
        REQUIRE_THROWS_AS(serialiseXml(std::string("\0", 1)), XmlException);
        REQUIRE_THROWS_AS(serialiseXml(std::string("\x01", 1)), XmlException);
        REQUIRE_THROWS_AS(serialiseXml(std::string("\x1F", 1)), XmlException);

        char const* const cstr = "from_cstr";
        char const* const nullCstr = nullptr;
        REQUIRE(serialiseXml(cstr) == "<root>from_cstr</root>");
        REQUIRE(serialiseXml(nullCstr) == "<root></root>");
        REQUIRE(serialiseXml("literal") == "<root>literal</root>");
        {
            std::ostringstream litOss;
            XmlWriter litWriter{litOss};
            // String literal with embedded NUL selects length-preserving literal overload and rejects illegal NUL
            REQUIRE_THROWS_AS(litWriter.write("a\0b"), XmlException);
        }
        {
            char shortBuf[8] = "ok";
            std::ostringstream bufOss;
            XmlWriter bufWriter{bufOss};
            bufWriter.write(shortBuf);
            REQUIRE(bufOss.str() == "<root>ok</root>");
        }
        {
            char fullBuf[4] = {'a', 'b', 'c', 'd'};
            std::ostringstream fullOss;
            XmlWriter fullWriter{fullOss};
            fullWriter.write(fullBuf);
            REQUIRE(fullOss.str() == "<root>abcd</root>");
        }
        {
            std::ostringstream intOss;
            XmlWriter intWriter{intOss};
            intWriter.write(42LL);
            REQUIRE(intOss.str() == "<root>42</root>");
        }
        {
            std::ostringstream uintOss;
            XmlWriter uintWriter{uintOss};
            uintWriter.write(42ULL);
            REQUIRE(uintOss.str() == "<root>42</root>");
        }
        {
            std::ostringstream char16Oss;
            XmlWriter char16Writer{char16Oss};
            char16Writer.write(char16_t{65});
            REQUIRE(char16Oss.str() == "<root>65</root>");
        }
        REQUIRE(serialiseXml(true) == "<root>true</root>");
        REQUIRE(serialiseXml(false) == "<root>false</root>");
        REQUIRE(serialiseXml(std::byte{0x2A}) == "<root>42</root>");
    }

    SECTION("Binary encodings")
    {
        std::vector<std::byte> const bytes{std::byte{0x0A}, std::byte{0x14}, std::byte{0xFF}};
        REQUIRE(serialiseXml(bytes, BinaryEncoding::Base64) == "<root>ChT/</root>");
        REQUIRE(serialiseXml(bytes, BinaryEncoding::Hex) == "<root>0A14FF</root>");
        REQUIRE(serialiseXml(std::vector<std::byte>{}, BinaryEncoding::Base64) == "<root></root>");
    }
}

TEST_CASE("XML writer formats composites, sequences, keys, and nullables", "[morpheus.serialisation.xml_writer.structures]")
{
    SECTION("Composites with valid and non-XML-name keys")
    {
        std::ostringstream oss;
        XmlWriter writer{oss};
        writer.beginComposite();
        writer.beginValue("valid_key-1.2");
        writer.write(std::int32_t{1});
        writer.endValue();
        writer.beginValue("123invalid");
        writer.write(std::int32_t{2});
        writer.endValue();
        writer.beginValue("a <b&c>");
        writer.write(std::int32_t{3});
        writer.endValue();
        writer.beginValue("k\t\n");
        writer.write(std::int32_t{5});
        writer.endValue();
        writer.beginValue("");
        writer.write(std::int32_t{4});
        writer.endValue();
        writer.endComposite();

        REQUIRE(
            oss.str() ==
            R"(<root><valid_key-1.2>1</valid_key-1.2><entry key="123invalid">2</entry><entry key="a &lt;b&amp;c&gt;">3</entry><entry key="k&#x09;&#x0A;">5</entry><entry key="">4</entry></root>)");

        // Boundary characters for isXmlNameStartChar ('A', 'Z', 'a', 'z', '_', '[') and isXmlNameChar ('0', '9')
        std::ostringstream ossBounds;
        XmlWriter boundsWriter{ossBounds};
        boundsWriter.beginComposite();
        boundsWriter.beginValue("A");
        boundsWriter.write(std::int32_t{1});
        boundsWriter.endValue();
        boundsWriter.beginValue("Z");
        boundsWriter.write(std::int32_t{2});
        boundsWriter.endValue();
        boundsWriter.beginValue("a");
        boundsWriter.write(std::int32_t{3});
        boundsWriter.endValue();
        boundsWriter.beginValue("z");
        boundsWriter.write(std::int32_t{4});
        boundsWriter.endValue();
        boundsWriter.beginValue("_");
        boundsWriter.write(std::int32_t{5});
        boundsWriter.endValue();
        boundsWriter.beginValue("[");
        boundsWriter.write(std::int32_t{6});
        boundsWriter.endValue();
        boundsWriter.beginValue("a0");
        boundsWriter.write(std::int32_t{7});
        boundsWriter.endValue();
        boundsWriter.beginValue("a9");
        boundsWriter.write(std::int32_t{8});
        boundsWriter.endValue();
        boundsWriter.endComposite();

        REQUIRE(ossBounds.str() == R"(<root><A>1</A><Z>2</Z><a>3</a><z>4</z><_>5</_><entry key="[">6</entry><a0>7</a0><a9>8</a9></root>)");
    }

    SECTION("Empty composite and empty sequence")
    {
        std::ostringstream oss1;
        XmlWriter w1{oss1};
        w1.beginComposite();
        w1.endComposite();
        REQUIRE(oss1.str() == "<root></root>");

        std::ostringstream oss2;
        XmlWriter w2{oss2};
        w2.beginSequence(0);
        w2.endSequence();
        REQUIRE(oss2.str() == "<root></root>");
    }

    SECTION("Nested nullables")
    {
        std::ostringstream oss;
        XmlWriter writer{oss};
        writer.beginSequence(3);
        // 0: outer null
        writer.beginNullable(true);
        writer.endNullable();
        // 1: outer present, inner null
        writer.beginNullable(false);
        writer.beginNullable(true);
        writer.endNullable();
        writer.endNullable();
        // 2: outer present, inner present (7)
        writer.beginNullable(false);
        writer.beginNullable(false);
        writer.write(std::int32_t{7});
        writer.endNullable();
        writer.endNullable();
        writer.endSequence();

        REQUIRE(oss.str() == R"(<root><item nil="true"/><item nil="true" some="1"/><item>7</item></root>)");
    }

    SECTION("SimpleTuple composite sequence")
    {
        std::vector<testing::SimpleTuple> const items{
            {1,  true,    {std::byte{1}, std::byte{2}, std::byte{3}}},
            {2, false, {std::byte{10}, std::byte{20}, std::byte{30}}}
        };
        REQUIRE(serialiseXml(items) == "<root><item><first>1</first><second>true</second><data>AQID</data></item>"
                                       "<item><first>2</first><second>false</second><data>ChQe</data></item></root>");
    }
}

TEST_CASE("XML writer error handling", "[morpheus.serialisation.xml_writer.errors]")
{
    SECTION("Structural misuse throws XmlException")
    {
        std::ostringstream oss;
        XmlWriter writer{oss};
        REQUIRE_THROWS_AS(writer.endComposite(), XmlException);
        REQUIRE_THROWS_AS(writer.endSequence(), XmlException);
        REQUIRE_THROWS_AS(writer.beginValue("k"), XmlException);

        writer.beginComposite();
        REQUIRE_THROWS_AS(writer.endSequence(), XmlException);
        REQUIRE_THROWS_AS(writer.write(std::int32_t{1}), XmlException);
        writer.beginValue("a");
        REQUIRE_THROWS_AS(writer.beginValue("b"), XmlException);
        writer.write(std::int32_t{1});
        writer.endValue();
        writer.endComposite();

        std::ostringstream oss2;
        XmlWriter writer2{oss2};
        writer2.beginSequence();
        REQUIRE_THROWS_AS(writer2.endComposite(), XmlException);
        REQUIRE_THROWS_AS(writer2.beginValue("k"), XmlException);
        writer2.endSequence();
    }

    SECTION("Stream write failures throw XmlException")
    {
        // Fail on writeRawChar ('<')
        LimitedStreamBuf buf0{0};
        std::ostream stream0{&buf0};
        XmlWriter writer0{stream0};
        REQUIRE_THROWS_AS(writer0.write(std::int32_t{1}), XmlException);

        // Fail on writeRaw ("root")
        LimitedStreamBuf buf2{2};
        std::ostream stream2{&buf2};
        XmlWriter writer2{stream2};
        REQUIRE_THROWS_AS(writer2.write(std::int32_t{1}), XmlException);

        struct XmlWriterCompositeGuard
        {
            XmlWriter& w;
            ~XmlWriterCompositeGuard() { w.endComposite(); }
        };
        struct XmlWriterSequenceGuard
        {
            XmlWriter& w;
            ~XmlWriterSequenceGuard() { w.endSequence(); }
        };

        // Safe unwinding of composite + sequence on persistently failed stream
        {
            LimitedStreamBuf buf6{6}; // enough for "<root>"
            std::ostream stream6{&buf6};
            XmlWriter writer{stream6};
            REQUIRE_THROWS_AS(
                [&]()
                {
                    writer.beginComposite();
                    XmlWriterCompositeGuard compGuard{writer};
                    writer.beginValue("k");
                    writer.write("this will fail");
                }(),
                XmlException);
        }

        // Unwinding inner composite pops unfinished inner sequence too, leaving outer composite intact
        {
            std::ostringstream oss;
            XmlWriter writer{oss};
            writer.beginComposite();
            writer.beginValue("inner");
            REQUIRE_THROWS_AS(
                [&]()
                {
                    writer.beginComposite();
                    XmlWriterCompositeGuard innerCompGuard{writer};
                    writer.beginValue("seq");
                    writer.beginSequence();
                    throw std::runtime_error("inner failure");
                }(),
                std::runtime_error);
            writer.endValue();
            writer.beginValue("next");
            writer.write(std::int32_t{42});
            writer.endValue();
            writer.endComposite();
            // Frame stack must now be completely empty (verifies inner Composite was popped alongside inner Sequence)
            REQUIRE_THROWS_AS(writer.endComposite(), XmlException);
        }

        // Unwinding endSequence() pops only a Sequence frame and leaves a Composite frame intact
        {
            std::ostringstream oss;
            XmlWriter writer{oss};
            writer.beginComposite();
            writer.beginValue("seq");
            REQUIRE_THROWS_AS(
                [&]()
                {
                    writer.beginSequence();
                    XmlWriterSequenceGuard seqGuard{writer};
                    throw std::runtime_error("seq failure");
                }(),
                std::runtime_error);
            writer.endValue();
            REQUIRE_THROWS_AS(
                [&]()
                {
                    XmlWriterSequenceGuard orphanSeqGuard{writer};
                    throw std::runtime_error("comp failure");
                }(),
                std::runtime_error);
            writer.endComposite();
        }

        // Serialising inside a destructor during an unrelated active exception still emits closing tags
        {
            std::string captured;
            struct DestructorXmlSerialiser
            {
                std::string& out;
                ~DestructorXmlSerialiser()
                {
                    std::ostringstream oss;
                    XmlWriter writer{oss};
                    writer.beginComposite();
                    writer.beginValue("items");
                    writer.beginSequence();
                    writer.write(std::int32_t{1});
                    writer.endSequence();
                    writer.endValue();
                    writer.endComposite();
                    out = oss.str();
                }
            };
            REQUIRE_THROWS_AS(
                [&]()
                {
                    DestructorXmlSerialiser const serialiseOnUnwind{captured};
                    throw std::runtime_error("unrelated active exception");
                }(),
                std::runtime_error);
            REQUIRE(captured == "<root><items><item>1</item></items></root>");
        }
    }
}

} // namespace morpheus::serialisation
