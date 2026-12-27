#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/serialisation/adapters/hex.hpp"
#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"
#include "morpheus/core/serialisation/sexp_writer.hpp"
#include "morpheus/serialisation/types/simple_tuple.hpp"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ostream>
#include <span>
#include <sstream>
#include <stdexcept>
#include <streambuf>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morpheus::serialisation
{

namespace
{

template <typename T>
std::string serialiseSexp(T const& value, BinaryEncoding const encoding = BinaryEncoding::Base64)
{
    std::ostringstream oss;
    SexpWriteSerialiser serialiser{std::in_place, oss, encoding};
    serialiser.serialise(value);
    return oss.str();
}

} // namespace

TEST_CASE("Sexp writer properties", "[morpheus.serialisation.sexp_writer.properties]")
{
    STATIC_REQUIRE(SexpWriter::canBeTextual());
    STATIC_REQUIRE(SexpWriter::isTextual());

    std::ostringstream oss;
    SexpWriter defaultWriter{oss};
    REQUIRE(defaultWriter.binaryEncoding() == BinaryEncoding::Base64);

    SexpWriter hexWriter{oss, BinaryEncoding::Hex};
    REQUIRE(hexWriter.binaryEncoding() == BinaryEncoding::Hex);
}

TEMPLATE_TEST_CASE("Sexp writer can write single native types",
                   "[morpheus.serialisation.sexp_writer.native]",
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
    if constexpr (std::is_same_v<TestType, bool>)
    {
        REQUIRE(serialiseSexp(true) == "true");
        REQUIRE(serialiseSexp(false) == "false");
    }
    else if constexpr (std::is_integral_v<TestType>)
    {
        using Limits = std::numeric_limits<TestType>;
        REQUIRE(serialiseSexp(Limits::min()) == conf::fmt::format("{}", Limits::min()));
        REQUIRE(serialiseSexp(Limits::lowest()) == conf::fmt::format("{}", Limits::lowest()));
        REQUIRE(serialiseSexp(Limits::max()) == conf::fmt::format("{}", Limits::max()));
    }
    else if constexpr (std::is_floating_point_v<TestType>)
    {
        REQUIRE(serialiseSexp(TestType{0}) == "0");
        REQUIRE(serialiseSexp(TestType{-0.0}) == "0");
        REQUIRE(serialiseSexp(TestType{2.75}) == "2.75");
        REQUIRE(serialiseSexp(TestType{-2.75}) == "-2.75");
        REQUIRE(serialiseSexp(std::numeric_limits<TestType>::infinity()) == "Infinity");
        REQUIRE(serialiseSexp(-std::numeric_limits<TestType>::infinity()) == "-Infinity");
        REQUIRE(serialiseSexp(std::numeric_limits<TestType>::quiet_NaN()) == "NaN");
    }
}

TEST_CASE("Sexp writer writes bytes, strings, escapes, and binary spans", "[morpheus.serialisation.sexp_writer.strings_and_bytes]")
{
    SECTION("Single byte")
    {
        std::ostringstream oss;
        SexpWriter writer{oss};
        writer.write(std::byte{0x2A});
        REQUIRE(oss.str() == "42");
    }

    SECTION("Strings, C-strings, literals, and escapes")
    {
        {
            std::ostringstream oss;
            SexpWriter writer{oss};
            writer.write("literal");
            REQUIRE(oss.str() == R"("literal")");
        }
        {
            std::ostringstream oss;
            SexpWriter writer{oss};
            writer.write("A\0B");
            REQUIRE(oss.str() == R"("A\0B")");
        }
        {
            std::ostringstream oss;
            SexpWriter writer{oss};
            writer.write(42LL);
            REQUIRE(oss.str() == "42");
        }
        {
            std::ostringstream oss;
            SexpWriter writer{oss};
            writer.write(42ULL);
            REQUIRE(oss.str() == "42");
        }
        {
            std::ostringstream oss;
            SexpWriter writer{oss};
            writer.write(char16_t{65});
            REQUIRE(oss.str() == "65");
        }
        {
            std::ostringstream oss;
            SexpWriter writer{oss};
            char const* const cstr = "cstr";
            writer.write(cstr);
            REQUIRE(oss.str() == R"("cstr")");
        }
        {
            std::ostringstream oss;
            SexpWriter writer{oss};
            char const* const nullStr = nullptr;
            writer.write(nullStr);
            REQUIRE(oss.str() == R"("")");
        }
        {
            std::string const special{"\"\\\n\r\t\0\x01\x1F ~\x7F\x80", 12};
            REQUIRE(serialiseSexp(special) == R"("\"\\\n\r\t\0\x01\x1F ~\x7F)" + std::string("\x80\"", 2));
        }
    }

    SECTION("Binary spans with Base64 and Hex")
    {
        std::vector<std::byte> const bytes{std::byte{0x01}, std::byte{0x02}, std::byte{0x03}};
        {
            std::ostringstream oss;
            SexpWriter writer{oss, BinaryEncoding::Base64};
            writer.write(std::span<std::byte const>{bytes});
            REQUIRE(oss.str() == R"("AQID")");
        }
        {
            std::ostringstream oss;
            SexpWriter writer{oss, BinaryEncoding::Hex};
            writer.write(std::span<std::byte const>{bytes});
            REQUIRE(oss.str() == R"("010203")");
        }
        {
            std::ostringstream oss;
            SexpWriter writer{oss, BinaryEncoding::Base64};
            writer.write(std::span<std::byte const>{});
            REQUIRE(oss.str() == R"("")");
        }
    }

    SECTION("Hex adapter")
    {
        std::ostringstream oss;
        SexpWriteSerialiser serialiser{std::in_place, oss};
        std::byte value{0xB4};
        serialise(serialiser, Hex{value});
        REQUIRE(oss.str() == R"("0xB4")");
    }
}

TEST_CASE("Sexp writer writes composites, sequences, keys, and nullables", "[morpheus.serialisation.sexp_writer.structures]")
{
    SECTION("Composites and sequences")
    {
        std::vector<testing::SimpleTuple> const items{
            {1,  true,    {std::byte{1}, std::byte{2}, std::byte{3}}},
            {2, false, {std::byte{10}, std::byte{20}, std::byte{30}}}
        };
        REQUIRE(serialiseSexp(items) == R"((((first 1) (second true) (data "AQID")) ((first 2) (second false) (data "ChQe"))))");
        REQUIRE(serialiseSexp(std::vector<int>{}) == "()");
        REQUIRE(serialiseSexp(std::vector<int>{1, 2, 3}) == "(1 2 3)");
    }

    SECTION("Empty composite and quoted/unquoted key boundaries")
    {
        {
            std::ostringstream oss;
            SexpWriter writer{oss};
            writer.beginComposite();
            writer.endComposite();
            REQUIRE(oss.str() == "()");
        }
        {
            std::ostringstream oss;
            SexpWriter writer{oss};
            writer.beginComposite();
            writer.beginValue("!plain~");
            writer.write(std::int32_t{1});
            writer.endValue();
            writer.beginValue("");
            writer.write(std::int32_t{2});
            writer.endValue();
            writer.beginValue("has space");
            writer.write(std::int32_t{3});
            writer.endValue();
            writer.beginValue("a(b)");
            writer.write(std::int32_t{4});
            writer.endValue();
            writer.beginValue("a)b");
            writer.write(std::int32_t{5});
            writer.endValue();
            writer.beginValue("a\"b");
            writer.write(std::int32_t{6});
            writer.endValue();
            writer.beginValue("a\\b");
            writer.write(std::int32_t{7});
            writer.endValue();
            writer.beginValue(std::string_view{"\x7F", 1});
            writer.write(std::int32_t{8});
            writer.endValue();
            writer.beginValue(std::string_view{"\x1F", 1});
            writer.write(std::int32_t{9});
            writer.endValue();
            writer.endComposite();

            REQUIRE(oss.str() == R"sexp(((!plain~ 1) ("" 2) ("has space" 3) ("a(b)" 4) ("a)b" 5) ("a\"b" 6) ("a\\b" 7) ("\x7F" 8) ("\x1F" 9)))sexp");
        }
    }

    SECTION("Nullables and nested nullables")
    {
        REQUIRE(serialiseSexp(std::optional<int>{}) == "nil");
        REQUIRE(serialiseSexp(std::optional<int>{42}) == "42");

        std::ostringstream oss;
        SexpWriter writer{oss};
        writer.beginSequence(4);
        // 0: nil
        writer.beginNullable(true);
        writer.endNullable();
        // 1: (some nil)
        writer.beginNullable(false);
        writer.beginNullable(true);
        writer.endNullable();
        writer.endNullable();
        // 2: (some (some nil))
        writer.beginNullable(false);
        writer.beginNullable(false);
        writer.beginNullable(true);
        writer.endNullable();
        writer.endNullable();
        writer.endNullable();
        // 3: 7
        writer.beginNullable(false);
        writer.beginNullable(false);
        writer.write(std::int32_t{7});
        writer.endNullable();
        writer.endNullable();
        writer.endSequence();

        REQUIRE(oss.str() == "(nil (some nil) (some (some nil)) 7)");
    }
}

TEST_CASE("Sexp writer error handling and exception unwinding", "[morpheus.serialisation.sexp_writer.error_handling]")
{
    SECTION("Mismatched structural calls")
    {
        std::ostringstream oss;
        SexpWriter writer{oss};
        REQUIRE_THROWS_AS(writer.endComposite(), SexpException);
        REQUIRE_THROWS_AS(writer.endSequence(), SexpException);
        REQUIRE_THROWS_AS(writer.endValue(), SexpException);
        REQUIRE_THROWS_AS(writer.beginValue("orphan"), SexpException);

        writer.beginSequence();
        REQUIRE_THROWS_AS(writer.endComposite(), SexpException);
        REQUIRE_THROWS_AS(writer.beginValue("in_seq"), SexpException);
        REQUIRE_THROWS_AS(writer.endValue(), SexpException);
        writer.endSequence();

        writer.beginComposite();
        REQUIRE_THROWS_AS(writer.endSequence(), SexpException);
        REQUIRE_THROWS_AS(writer.endValue(), SexpException);
        writer.endComposite();
    }

    SECTION("Stream write failure on sputn and sputc and safe composite unwinding")
    {
        struct FailingOutStreamBuf : std::streambuf
        {
            std::size_t allowedChars = 0;

            int_type overflow(int_type const ch) override
            {
                if (allowedChars == 0)
                    return traits_type::eof();
                --allowedChars;
                return ch;
            }

            std::streamsize xsputn(char const* /*s*/, std::streamsize const count) override
            {
                auto const toWrite = static_cast<std::streamsize>(std::min(static_cast<std::size_t>(count), allowedChars));
                allowedChars -= static_cast<std::size_t>(toWrite);
                return toWrite;
            }
        };

        // Fail on sputc
        {
            FailingOutStreamBuf buf;
            buf.allowedChars = 0;
            std::ostream failingStream{&buf};
            SexpWriter writer{failingStream};
            REQUIRE_THROWS_AS(writer.beginComposite(), SexpException);
        }

        // Fail on sputn
        {
            FailingOutStreamBuf buf;
            buf.allowedChars = 1;
            std::ostream failingStream{&buf};
            SexpWriter writer{failingStream};
            REQUIRE_THROWS_AS(writer.write("hello"), SexpException);
        }

        struct WriterCompositeGuard
        {
            SexpWriter& w;
            ~WriterCompositeGuard() { w.endComposite(); }
        };
        struct WriterValueGuard
        {
            SexpWriter& w;
            ~WriterValueGuard() { w.endValue(); }
        };
        struct WriterSequenceGuard
        {
            SexpWriter& w;
            ~WriterSequenceGuard() { w.endSequence(); }
        };

        // Unwind scoped composite + value cleanly when inner write throws
        {
            FailingOutStreamBuf buf;
            buf.allowedChars = 5; // enough for "(" + "(k " + partial
            std::ostream failingStream{&buf};
            SexpWriter writer{failingStream};
            REQUIRE_THROWS_AS(
                [&]()
                {
                    writer.beginComposite();
                    WriterCompositeGuard compGuard{writer};
                    writer.beginValue("k");
                    WriterValueGuard valGuard{writer};
                    writer.write("this will fail");
                }(),
                SexpException);
        }

        // Unwinding inner composite with an unfinished inner sequence pops both Sequence and inner Composite, leaving outer Value intact
        {
            std::ostringstream oss;
            SexpWriter writer{oss};
            writer.beginComposite();
            writer.beginValue("inner");
            REQUIRE_THROWS_AS(
                [&]()
                {
                    writer.beginComposite();
                    WriterCompositeGuard innerCompGuard{writer};
                    writer.beginSequence();
                    throw std::runtime_error("inner failure");
                }(),
                std::runtime_error);
            writer.endValue();
            writer.beginValue("next");
            writer.write(std::int32_t{42});
            writer.endValue();
            writer.endComposite();
        }

        // Unwinding endValue() pops only a Value frame and leaves a Composite frame intact
        {
            std::ostringstream oss;
            SexpWriter writer{oss};
            writer.beginComposite();
            REQUIRE_THROWS_AS(
                [&]()
                {
                    writer.beginValue("k");
                    WriterValueGuard valGuard{writer};
                    throw std::runtime_error("value failure");
                }(),
                std::runtime_error);
            // Value was popped, Composite remains intact
            // Guard runs endValue() when top frame is Composite (not Value): must not pop Composite
            REQUIRE_THROWS_AS(
                [&]()
                {
                    // Guard runs endValue() when top frame is Composite (not Value): must not pop Composite
                    WriterValueGuard orphanValGuard{writer};
                    throw std::runtime_error("composite failure");
                }(),
                std::runtime_error);
            writer.endComposite();
        }

        // Unwinding endSequence() pops only a Sequence frame and leaves a Composite frame intact
        {
            std::ostringstream oss;
            SexpWriter writer{oss};
            writer.beginComposite();
            writer.beginValue("seq");
            REQUIRE_THROWS_AS(
                [&]()
                {
                    writer.beginSequence();
                    WriterSequenceGuard seqGuard{writer};
                    throw std::runtime_error("sequence failure");
                }(),
                std::runtime_error);
            // Sequence was popped, Value and Composite remain intact
            writer.endValue();
            REQUIRE_THROWS_AS(
                [&]()
                {
                    // Guard runs endSequence() when top frame is Composite (not Sequence): must not pop Composite
                    WriterSequenceGuard orphanSeqGuard{writer};
                    throw std::runtime_error("composite failure");
                }(),
                std::runtime_error);
            writer.endComposite();
        }

        // Serialising inside a destructor during an unrelated active exception must still emit all closing delimiters
        {
            std::string captured;
            struct DestructorSerialiser
            {
                std::string& out;
                ~DestructorSerialiser()
                {
                    std::ostringstream oss;
                    SexpWriter writer{oss};
                    writer.beginComposite();
                    writer.beginValue("items");
                    writer.beginSequence();
                    writer.write(std::int32_t{1});
                    writer.write(std::int32_t{2});
                    writer.endSequence();
                    writer.endValue();
                    writer.endComposite();
                    out = oss.str();
                }
            };
            REQUIRE_THROWS_AS(
                [&]()
                {
                    DestructorSerialiser const serialiseOnUnwind{captured};
                    throw std::runtime_error("unrelated active exception");
                }(),
                std::runtime_error);
            REQUIRE(captured == "((items (1 2)))");
        }
    }
}

} // namespace morpheus::serialisation
