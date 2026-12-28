#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/serialisation/adapters/hex.hpp"
#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"
#include "morpheus/core/serialisation/yaml_writer.hpp"
#include "morpheus/serialisation/types/simple_tuple.hpp"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <streambuf>
#include <string>
#include <string_view>
#include <vector>

namespace morpheus::serialisation
{

namespace
{

template <class T>
std::string serialiseYaml(T const& value, BinaryEncoding const encoding = BinaryEncoding::Base64)
{
    std::ostringstream oss;
    YamlWriteSerialiser serialiser{std::in_place, oss, encoding};
    serialiser.serialise(value);
    return oss.str();
}

class FailingOutputBuffer : public std::streambuf
{
public:
    explicit FailingOutputBuffer(std::size_t const allowedBytes = 0)
        : mRemaining(allowedBytes)
    {}

protected:
    int_type overflow(int_type const /*ch*/) override { return traits_type::eof(); }

    std::streamsize xsputn(char const* /*s*/, std::streamsize const count) override
    {
        auto const toWrite = static_cast<std::size_t>(count) < mRemaining ? static_cast<std::size_t>(count) : mRemaining;
        mRemaining -= toWrite;
        return static_cast<std::streamsize>(toWrite);
    }

private:
    std::size_t mRemaining = 0;
};

} // namespace

TEMPLATE_TEST_CASE("YAML writer can write single native types",
                   "[morpheus.serialisation.yaml_writer.native]",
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
        REQUIRE(serialiseYaml(std::numeric_limits<TestType>::min()) == conf::fmt::format("{}", std::numeric_limits<TestType>::min()));
        REQUIRE(serialiseYaml(std::numeric_limits<TestType>::lowest()) == conf::fmt::format("{}", std::numeric_limits<TestType>::lowest()));
        REQUIRE(serialiseYaml(std::numeric_limits<TestType>::max()) == conf::fmt::format("{}", std::numeric_limits<TestType>::max()));
    }
    else if constexpr (std::is_floating_point_v<TestType>)
    {
        REQUIRE(serialiseYaml(TestType(0)) == "0");
        REQUIRE(serialiseYaml(TestType(-0.0)) == "-0.0");
        REQUIRE(serialiseYaml(TestType(2.75)) == "2.75");
        REQUIRE(serialiseYaml(TestType(-2.75)) == "-2.75");
        REQUIRE(serialiseYaml(std::numeric_limits<TestType>::infinity()) == ".inf");
        REQUIRE(serialiseYaml(-std::numeric_limits<TestType>::infinity()) == "-.inf");
        REQUIRE(serialiseYaml(std::numeric_limits<TestType>::quiet_NaN()) == ".nan");
    }
}

TEST_CASE("YAML writer formats strings, bytes, keys, and nullables", "[morpheus.serialisation.yaml_writer.strings_and_bytes]")
{
    SECTION("Strings and C-strings")
    {
        REQUIRE(serialiseYaml(std::string("Hello World")) == R"("Hello World")");
        REQUIRE(serialiseYaml(std::string("")) == R"("")");
        REQUIRE(serialiseYaml(std::string("a\nb\rc\td\"e\\f")) == R"("a\nb\rc\td\"e\\f")");
        std::string const withControl{"\0\x01\x1F \x7E\x7F\x80", 7};
        REQUIRE(serialiseYaml(withControl) == "\"\\0\\x01\\x1F ~\\x7F\x80\"");

        char const* const cstr = "from_cstr";
        char const* const nullCstr = nullptr;
        REQUIRE(serialiseYaml(cstr) == R"("from_cstr")");
        REQUIRE(serialiseYaml(nullCstr) == R"("")");
        REQUIRE(serialiseYaml("literal") == R"("literal")");
        REQUIRE(serialiseYaml("a\0b") == R"("a\0b")");
        {
            char mutableBuf[8] = "abc";
            std::ostringstream oss1;
            YamlWriter w1{oss1};
            w1.write(mutableBuf);
            REQUIRE(oss1.str() == R"("abc")");

            char fullBuf[4] = {'a', 'b', 'c', 'd'};
            std::ostringstream oss2;
            YamlWriter w2{oss2};
            w2.write(fullBuf);
            REQUIRE(oss2.str() == R"("abcd")");
        }
        REQUIRE(serialiseYaml(42LL) == "42");
        REQUIRE(serialiseYaml(42ULL) == "42");
        REQUIRE(serialiseYaml(1.5L) == "1.5");
        REQUIRE(serialiseYaml(true) == "true");
        REQUIRE(serialiseYaml(false) == "false");
        REQUIRE(serialiseYaml(std::byte{0x2A}) == "42");
    }

    SECTION("Binary encodings")
    {
        std::vector<std::byte> const bytes{std::byte{0x01}, std::byte{0x02}, std::byte{0xFF}};
        REQUIRE(serialiseYaml(bytes, BinaryEncoding::Base64) == R"("AQL/")");
        REQUIRE(serialiseYaml(bytes, BinaryEncoding::Hex) == R"("0102FF")");

        std::ostringstream oss;
        YamlWriter writer{oss, BinaryEncoding::Hex};
        REQUIRE(writer.binaryEncoding() == BinaryEncoding::Hex);
        REQUIRE(YamlWriter::canBeTextual());
        REQUIRE(YamlWriter::isTextual());
    }

    SECTION("Key quoting rules and character boundaries")
    {
        auto writeSingleKey = [](std::string_view const key)
        {
            std::ostringstream oss;
            YamlWriter writer{oss};
            writer.beginComposite();
            writer.beginValue(key);
            writer.write(std::int32_t{1});
            writer.endValue();
            writer.endComposite();
            return oss.str();
        };

        // Valid unquoted first & subsequent char boundaries
        REQUIRE(writeSingleKey("A") == "A: 1");
        REQUIRE(writeSingleKey("Z") == "Z: 1");
        REQUIRE(writeSingleKey("a") == "a: 1");
        REQUIRE(writeSingleKey("z") == "z: 1");
        REQUIRE(writeSingleKey("_") == "_: 1");
        REQUIRE(writeSingleKey("aA") == "aA: 1");
        REQUIRE(writeSingleKey("aZ") == "aZ: 1");
        REQUIRE(writeSingleKey("aa") == "aa: 1");
        REQUIRE(writeSingleKey("az") == "az: 1");
        REQUIRE(writeSingleKey("a0") == "a0: 1");
        REQUIRE(writeSingleKey("a9") == "a9: 1");
        REQUIRE(writeSingleKey("a_") == "a_: 1");
        REQUIRE(writeSingleKey("a-") == "a-: 1");
        REQUIRE(writeSingleKey("a.") == "a.: 1");
        REQUIRE(writeSingleKey("plain_key-1.0") == "plain_key-1.0: 1");

        // Invalid first & subsequent char boundaries -> must be quoted
        REQUIRE(writeSingleKey("") == "\"\": 1");
        REQUIRE(writeSingleKey("@") == "\"@\": 1");
        REQUIRE(writeSingleKey("[") == "\"[\": 1");
        REQUIRE(writeSingleKey("`") == "\"`\": 1");
        REQUIRE(writeSingleKey("{") == "\"{\": 1");
        REQUIRE(writeSingleKey("123start") == "\"123start\": 1");
        REQUIRE(writeSingleKey("a/") == "\"a/\": 1");
        REQUIRE(writeSingleKey("a:") == "\"a:\": 1");
        REQUIRE(writeSingleKey("a@") == "\"a@\": 1");
        REQUIRE(writeSingleKey("a[") == "\"a[\": 1");
        REQUIRE(writeSingleKey("a`") == "\"a`\": 1");
        REQUIRE(writeSingleKey("a{") == "\"a{\": 1");
        REQUIRE(writeSingleKey("has space:colon") == "\"has space:colon\": 1");

        // YAML 1.2 Core Schema keywords -> must be quoted
        for (auto const* const kw : {"null", "Null", "NULL", "~", "true", "True", "TRUE", "false", "False", "FALSE"})
            REQUIRE(writeSingleKey(kw) == conf::fmt::format("\"{}\": 1", kw));
    }

    SECTION("Nested nullables")
    {
        std::ostringstream oss;
        YamlWriter writer{oss};
        writer.beginSequence(3);
        writer.beginNullable(true);
        writer.endNullable();
        writer.beginNullable(false);
        writer.beginNullable(true);
        writer.endNullable();
        writer.endNullable();
        writer.beginNullable(false);
        writer.beginNullable(false);
        writer.beginNullable(true);
        writer.endNullable();
        writer.endNullable();
        writer.endNullable();
        writer.endSequence();

        REQUIRE(oss.str() == "- null\n"
                             "- !some:1 null\n"
                             "- !some:2 null");
    }
}

TEST_CASE("YAML writer formats composites and sequences", "[morpheus.serialisation.yaml_writer.structures]")
{
    SECTION("Empty composite and sequence at root and nested")
    {
        std::ostringstream oss;
        YamlWriter writer{oss};
        writer.beginComposite();
        writer.beginValue("empty_obj");
        writer.beginComposite();
        writer.endComposite();
        writer.endValue();
        writer.beginValue("empty_seq");
        writer.beginSequence(0);
        writer.endSequence();
        writer.endValue();
        writer.endComposite();

        REQUIRE(oss.str() == "empty_obj: {}\n"
                             "empty_seq: []");

        std::ostringstream rootObj;
        YamlWriter objWriter{rootObj};
        objWriter.beginComposite();
        objWriter.endComposite();
        REQUIRE(rootObj.str() == "{}");

        std::ostringstream rootSeq;
        YamlWriter seqWriter{rootSeq};
        seqWriter.beginSequence(0);
        seqWriter.endSequence();
        REQUIRE(rootSeq.str() == "[]");
    }

    SECTION("Deeply nested composite indentation (depth >= 2)")
    {
        std::ostringstream oss;
        YamlWriter writer{oss};
        writer.beginComposite();
        writer.beginValue("a");
        writer.beginComposite();
        writer.beginValue("b");
        writer.beginComposite();
        writer.beginValue("c");
        writer.write(std::int32_t{42});
        writer.endValue();
        writer.endComposite();
        writer.endValue();
        writer.endComposite();
        writer.endValue();
        writer.endComposite();

        REQUIRE(oss.str() == "a:\n"
                             "  b:\n"
                             "    c: 42");
    }

    SECTION("Composite sequence layout")
    {
        std::vector<testing::SimpleTuple> const items{
            {1,  true,    {std::byte{1}, std::byte{2}, std::byte{3}}},
            {2, false, {std::byte{10}, std::byte{20}, std::byte{30}}}
        };
        REQUIRE(serialiseYaml(items) == "-\n"
                                        "  first: 1\n"
                                        "  second: true\n"
                                        "  data: \"AQID\"\n"
                                        "-\n"
                                        "  first: 2\n"
                                        "  second: false\n"
                                        "  data: \"ChQe\"");
    }
}

TEST_CASE("YAML writer reports stream and state errors", "[morpheus.serialisation.yaml_writer.errors]")
{
    SECTION("State misuse")
    {
        std::ostringstream oss;
        YamlWriter writer{oss};
        REQUIRE_THROWS_AS(writer.endComposite(), YamlException);
        REQUIRE_THROWS_AS(writer.endSequence(), YamlException);
        REQUIRE_THROWS_AS(writer.beginValue("k"), YamlException);

        writer.beginSequence();
        REQUIRE_THROWS_AS(writer.endComposite(), YamlException);
        REQUIRE_THROWS_AS(writer.beginValue("k"), YamlException);
        writer.endSequence();

        writer.beginComposite();
        REQUIRE_THROWS_AS(writer.endSequence(), YamlException);
        writer.endComposite();
    }

    SECTION("Safe exception unwinding in endComposite preserves outer composite")
    {
        std::ostringstream oss;
        YamlWriter writer{oss};
        struct UnwindGuard
        {
            YamlWriter& w;
            ~UnwindGuard() { w.endComposite(); }
        };

        writer.beginComposite();
        writer.beginValue("inner");
        REQUIRE_THROWS_AS(
            [&]()
            {
                writer.beginComposite();
                UnwindGuard guard{writer};
                writer.beginValue("items");
                writer.beginSequence();
                throw std::runtime_error("boom");
            }(),
            std::runtime_error);
        writer.endValue();
        // Outer composite must remain intact and usable after inner composite + sequence unwound.
        writer.beginValue("after");
        writer.write(std::int32_t{7});
        writer.endValue();
        writer.endComposite();

        REQUIRE(oss.str() == "inner:\n  items:\nafter: 7");
        // Stack must now be empty (both inner sequence and inner composite were unwound).
        REQUIRE_THROWS_AS(writer.endComposite(), YamlException);

        // A writer constructed inside a destructor while an unrelated exception is
        // already in flight must still emit '{}' for a normal empty composite.
        std::string inFlightOutput;
        struct InFlightWriterGuard
        {
            std::string& out;
            ~InFlightWriterGuard()
            {
                std::ostringstream localOss;
                YamlWriter localWriter{localOss};
                localWriter.beginComposite();
                localWriter.endComposite();
                out = localOss.str();
            }
        };
        REQUIRE_THROWS_AS(
            [&]()
            {
                InFlightWriterGuard guard{inFlightOutput};
                throw std::runtime_error("outer");
            }(),
            std::runtime_error);
        REQUIRE(inFlightOutput == "{}");
    }

    SECTION("Failing stream writes")
    {
        FailingOutputBuffer zeroBuf{0};
        std::ostream zeroStream{&zeroBuf};
        YamlWriter writer1{zeroStream};
        REQUIRE_THROWS_AS(writer1.write(std::int32_t{42}), YamlException);

        FailingOutputBuffer oneBuf{1};
        std::ostream oneStream{&oneBuf};
        YamlWriter writer2{oneStream};
        writer2.beginComposite();
        // Key "a" writes 1 byte, then ':' fails in writeRawChar
        REQUIRE_THROWS_AS(writer2.beginValue("a"), YamlException);
    }
}

} // namespace morpheus::serialisation
