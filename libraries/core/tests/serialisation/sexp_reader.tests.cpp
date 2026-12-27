#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/conformance/value_types.hpp"
#include "morpheus/core/serialisation/adapters/hex.hpp"
#include "morpheus/core/serialisation/adapters/std/indirect.hpp"
#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/pair.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"
#include "morpheus/core/serialisation/sexp_reader.hpp"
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
T deserialiseSexp(std::string_view const input, BinaryEncoding const encoding = BinaryEncoding::Base64)
{
    std::istringstream iss{std::string{input}};
    SexpReadSerialiser serialiser{std::in_place, iss, encoding};
    return serialiser.template deserialise<T>();
}

} // namespace

TEST_CASE("Sexp reader special member functions and properties", "[morpheus.serialisation.sexp_reader.special_member_functions]")
{
    STATIC_REQUIRE(SexpReader::canBeTextual());
    STATIC_REQUIRE(SexpReader::isTextual());
    STATIC_REQUIRE(std::is_constructible_v<SexpReader, std::istream&, BinaryEncoding>);
    STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<SexpReader>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<SexpReader>);
    STATIC_REQUIRE(std::is_move_constructible_v<SexpReader>);
    STATIC_REQUIRE(std::is_move_assignable_v<SexpReader>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<SexpReader>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<SexpReader>);

    std::istringstream iss{""};
    SexpReader defaultReader{iss};
    REQUIRE(defaultReader.binaryEncoding() == BinaryEncoding::Base64);

    SexpReader hexReader{iss, BinaryEncoding::Hex};
    REQUIRE(hexReader.binaryEncoding() == BinaryEncoding::Hex);

    SexpReader movedConstructed{std::move(hexReader)};
    REQUIRE(movedConstructed.binaryEncoding() == BinaryEncoding::Hex);
    movedConstructed = std::move(defaultReader);
    REQUIRE(movedConstructed.binaryEncoding() == BinaryEncoding::Base64);
}

TEMPLATE_TEST_CASE("Sexp reader can read single native types",
                   "[morpheus.serialisation.sexp_reader.native]",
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
        REQUIRE(deserialiseSexp<bool>("true") == true);
        REQUIRE(deserialiseSexp<bool>("false") == false);
    }
    else if constexpr (std::is_integral_v<TestType>)
    {
        using Limits = std::numeric_limits<TestType>;
        REQUIRE(deserialiseSexp<TestType>(conf::fmt::format("{}", Limits::min())) == Limits::min());
        REQUIRE(deserialiseSexp<TestType>(conf::fmt::format("{}", Limits::lowest())) == Limits::lowest());
        REQUIRE(deserialiseSexp<TestType>(conf::fmt::format("{}", Limits::max())) == Limits::max());
    }
    else if constexpr (std::is_floating_point_v<TestType>)
    {
        REQUIRE(deserialiseSexp<TestType>("0") == TestType{0});
        REQUIRE(deserialiseSexp<TestType>("-0") == TestType{0});
        REQUIRE(deserialiseSexp<TestType>("2.75") == TestType{2.75});
        REQUIRE(deserialiseSexp<TestType>("-2.75") == TestType{-2.75});
        auto const posInf = deserialiseSexp<TestType>("Infinity");
        auto const negInf = deserialiseSexp<TestType>("-Infinity");
        REQUIRE((std::isinf(posInf) && posInf > TestType{0}));
        REQUIRE((std::isinf(negInf) && negInf < TestType{0}));
        REQUIRE(std::isnan(deserialiseSexp<TestType>("NaN")));
    }
}

TEST_CASE("Sexp reader parses composites, sequences, whitespace, escapes, and nullables", "[morpheus.serialisation.sexp_reader.structures]")
{
    std::vector<testing::SimpleTuple> const expected{
        {1,  true,    {std::byte{1}, std::byte{2}, std::byte{3}}},
        {2, false, {std::byte{10}, std::byte{20}, std::byte{30}}}
    };

    SECTION("Compact and multi-line whitespace")
    {
        std::string_view const compact = R"((((first 1) (second true) (data "AQID")) ((first 2) (second false) (data "ChQe"))))";
        REQUIRE(deserialiseSexp<std::vector<testing::SimpleTuple>>(compact) == expected);

        std::string_view const multiline = "(\r\n"
                                           "  (\t(first 1)\n"
                                           "     (second true)\n"
                                           "     (data \"AQID\"))\r\n"
                                           "  (\t(first 2)\n"
                                           "     (second false)\n"
                                           "     (data \"ChQe\"))\n"
                                           ")";
        REQUIRE(deserialiseSexp<std::vector<testing::SimpleTuple>>(multiline) == expected);
    }

    SECTION("String escapes, hex boundaries, and quoted keys")
    {
        std::string const expectedStr{"\"\\\n\r\t\0\x09\x10\xAF\xaf\x01\x1F\x7F", 13};
        REQUIRE(deserialiseSexp<std::string>(R"("\"\\\n\r\t\0\x09\x10\xAF\xaf\x01\x1F\x7F")") == expectedStr);

        std::istringstream iss{R"((("my key" 42) (emptyObj ()) (emptySeq ())))"};
        SexpReader reader{iss};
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

    SECTION("Nullables including lookahead unread paths")
    {
        REQUIRE(deserialiseSexp<std::optional<int>>("nil") == std::nullopt);
        REQUIRE(deserialiseSexp<std::optional<int>>("42") == 42);
        REQUIRE(deserialiseSexp<std::optional<std::vector<int>>>("(1 2 3)") == std::vector<int>{1, 2, 3});
        REQUIRE(deserialiseSexp<std::optional<std::vector<std::string>>>(R"(("a" "b"))") == std::vector<std::string>{"a", "b"});

        // Whitespace between '(' and 'some'
        {
            std::istringstream iss{"(  some nil)"};
            SexpReader reader{iss};
            REQUIRE(reader.beginNullable() == false);
            REQUIRE(reader.beginNullable() == true);
            reader.endNullable();
            reader.endNullable();
        }

        // List starting with '(s' that is NOT 'some' (exercises unread path)
        {
            std::istringstream iss{"(sample 1)"};
            SexpReader reader{iss};
            REQUIRE(reader.beginNullable() == false);
            (void)reader.beginSequence();
            // Consume via raw read of composite or check that '(' was restored
            REQUIRE_THROWS_AS(reader.read<int>(), SexpException);
        }

        // Atom starting with 'n' that is NOT 'nil' (exercises unread path)
        REQUIRE_THROWS_AS(deserialiseSexp<std::optional<int>>("nope"), SexpException);

        // readElements with explicit size
        {
            std::istringstream iss{"(10 20 30)"};
            SexpReader reader{iss};
            (void)reader.beginSequence();
            std::vector<int> values;
            for (int const v : reader.readElements<int>([&]() { return reader.read<int>(); }, std::size_t{3}))
                values.push_back(v);
            reader.endSequence();
            REQUIRE(values == std::vector<int>{10, 20, 30});
        }
    }

    SECTION("Hex adapter")
    {
        std::istringstream iss{R"("0xB4")"};
        SexpReadSerialiser serialiser{std::in_place, iss};
        std::byte value{};
        deserialise(serialiser, Hex{value});
        REQUIRE(value == std::byte{0xB4});
    }

    SECTION("Character integer types and long double")
    {
        {
            std::istringstream iss{"0"};
            SexpReader reader{iss};
            REQUIRE(reader.read<char16_t>() == std::numeric_limits<char16_t>::min());
        }
        {
            std::istringstream iss{"65535"};
            SexpReader reader{iss};
            REQUIRE(reader.read<char16_t>() == std::numeric_limits<char16_t>::max());
        }
        {
            std::istringstream iss{"66"};
            SexpReader reader{iss};
            REQUIRE(reader.read<char32_t>() == char32_t{66});
        }
        {
            auto const minStr = conf::fmt::format("{}", static_cast<std::int64_t>(std::numeric_limits<wchar_t>::min()));
            std::istringstream iss{minStr};
            SexpReader reader{iss};
            REQUIRE(reader.read<wchar_t>() == std::numeric_limits<wchar_t>::min());
        }
        {
            auto const maxStr = conf::fmt::format("{}", static_cast<std::int64_t>(std::numeric_limits<wchar_t>::max()));
            std::istringstream iss{maxStr};
            SexpReader reader{iss};
            REQUIRE(reader.read<wchar_t>() == std::numeric_limits<wchar_t>::max());
        }
        {
            std::istringstream iss{"-1"};
            SexpReader reader{iss};
            REQUIRE_THROWS_AS(reader.read<char16_t>(), SexpException);
        }
        {
            std::istringstream iss{"65536"};
            SexpReader reader{iss};
            REQUIRE_THROWS_AS(reader.read<char16_t>(), SexpException);
        }
        {
            std::istringstream iss{"3.25"};
            SexpReader reader{iss};
            REQUIRE(reader.read<long double>() == 3.25L);
        }
    }
}

TEST_CASE("Sexp reader rejects malformed inputs with SexpException", "[morpheus.serialisation.sexp_reader.error_handling]")
{
    SECTION("Scalar type mismatches, delimiters, and overflow")
    {
        REQUIRE_THROWS_AS(deserialiseSexp<bool>(""), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<bool>("yes"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::int32_t>("not_an_int"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::int32_t>("("), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::int32_t>(")"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::int32_t>(R"("123")"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::uint8_t>("999"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<float>("not_a_float"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<double>("not_a_float"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<long double>("not_a_float"), SexpException);
    }

    SECTION("Invalid strings and escapes")
    {
        using Catch::Matchers::ContainsSubstring;
        REQUIRE_THROWS_AS(deserialiseSexp<std::string>("unquoted"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::string>(""), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::string>(R"("unterminated)"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::string>("\"\\", BinaryEncoding::Base64), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::string>(R"("\q")"), SexpException);
        REQUIRE_THROWS_WITH(deserialiseSexp<std::string>(R"("\x")"), ContainsSubstring("Truncated hex escape"));
        REQUIRE_THROWS_WITH(deserialiseSexp<std::string>("\"\\x1"), ContainsSubstring("Truncated hex escape"));
        REQUIRE_THROWS_WITH(deserialiseSexp<std::string>(R"("\x1")"), ContainsSubstring("Invalid hex escape"));
        REQUIRE_THROWS_AS(deserialiseSexp<std::string>(R"("\x/0")"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::string>(R"("\x:0")"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::string>(R"("\x@0")"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::string>(R"("\xG0")"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::string>(R"("\x`0")"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::string>(R"("\xg0")"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::string>(R"("\x0G")"), SexpException);
    }

    SECTION("Invalid binary encodings")
    {
        REQUIRE_THROWS_AS(deserialiseSexp<std::vector<std::byte>>(R"("!!!")", BinaryEncoding::Base64), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::vector<std::byte>>(R"("0G")", BinaryEncoding::Hex), SexpException);
    }

    SECTION("Structural errors and API misuse")
    {
        REQUIRE_THROWS_AS((deserialiseSexp<std::pair<int, int>>("(1 2 3)")), SexpException);
        REQUIRE_THROWS_AS((deserialiseSexp<std::pair<int, int>>("(1)")), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::vector<int>>("(1 2"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::vector<int>>(""), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<testing::SimpleTuple>(R"(((wrong 1) (second true) (data "AQID")))"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<testing::SimpleTuple>(R"(((first 1) (second true) (data "AQID"))"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<testing::SimpleTuple>(R"(((first 1 2) (second true) (data "AQID")))"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<testing::SimpleTuple>(""), SexpException);

        // Missing ')' after (some nil
        REQUIRE_THROWS_AS(deserialiseSexp<std::optional<std::optional<int>>>("(some nil"), SexpException);

        // Non-list composite / sequence, missing key, list key, reading value without beginValue
        REQUIRE_THROWS_AS(deserialiseSexp<testing::SimpleTuple>("42"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<std::vector<int>>("42"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<testing::SimpleTuple>("()"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<testing::SimpleTuple>("(((nested) 1))"), SexpException);
        REQUIRE_THROWS_AS(deserialiseSexp<testing::SimpleTuple>("(not_a_pair)"), SexpException);

        // Direct API misuse
        {
            std::istringstream iss{"()"};
            SexpReader reader{iss};
            REQUIRE_THROWS_AS(reader.endComposite(), SexpException);
            REQUIRE_THROWS_AS(reader.endSequence(), SexpException);
            REQUIRE_THROWS_AS(reader.beginValue("orphan"), SexpException);
            reader.endValue();
            reader.endNullable();
            auto gen = reader.readElements<int>([]() { return 0; }, std::nullopt);
            REQUIRE(gen.begin() == gen.end());

            reader.beginComposite();
            REQUIRE_THROWS_AS(reader.read<int>(), SexpException);
            REQUIRE_THROWS_AS(reader.endSequence(), SexpException);
            reader.endComposite();
        }
        {
            std::istringstream iss{"()"};
            SexpReader reader{iss};
            (void)reader.beginSequence();
            REQUIRE_THROWS_AS(reader.endComposite(), SexpException);
            REQUIRE_THROWS_AS(reader.beginValue("in_seq"), SexpException);
            reader.endSequence();
        }

        // Composite unwinding pops unfinished inner Sequence frame cleanly so outer composite remains intact
        {
            std::istringstream iss{"((inner ((value (nope)))) (next 42))"};
            SexpReadSerialiser serialiser{std::in_place, iss};
            auto outerScope = makeScopedComposite(serialiser.reader());
            REQUIRE_THROWS_AS(serialiser.deserialise<conf::vt::indirect<std::vector<int>>>("inner"), SexpException);
            REQUIRE(serialiser.deserialise<int>("next") == 42);
        }

        // Composite & nullable unwinding when inner deserialisation throws
        REQUIRE_THROWS_AS((deserialiseSexp<conf::vt::indirect<std::vector<int>>>("((value (nope)))")), SexpException);
        REQUIRE_THROWS_AS((deserialiseSexp<std::optional<std::optional<int>>>("(some nope)")), SexpException);

        // Sequence unwinding via makeScopedSequence with remaining unread elements pops its Sequence frame cleanly so outer composite remains intact
        {
            std::istringstream iss{"((inner (nope 2)) (next 42))"};
            SexpReadSerialiser serialiser{std::in_place, iss};
            auto outerScope = makeScopedComposite(serialiser.reader());
            REQUIRE_THROWS_AS(
                [&]()
                {
                    auto valueScope = makeScopedValue(serialiser.reader(), "inner");
                    auto seqScope = makeScopedSequence(serialiser.reader());
                    (void)serialiser.reader().read<int>();
                }(),
                SexpException);
            REQUIRE(serialiser.deserialise<int>("next") == 42);
        }

        // Nesting depth boundary: 256 nested lists succeed, 257 throws SexpException with nesting depth error
        {
            std::string okNested(256, '(');
            okNested.append(256, ')');
            std::istringstream okIss{okNested};
            SexpReader okReader{okIss};
            (void)okReader.beginSequence();
        }
        {
            std::string tooDeep(257, '(');
            tooDeep.append(257, ')');
            REQUIRE_THROWS_WITH(deserialiseSexp<std::vector<int>>(tooDeep), Catch::Matchers::ContainsSubstring("nesting depth"));
        }
    }

    SECTION("Stream read error (badbit) throws SexpException")
    {
        struct FailingStreamBuf : std::streambuf
        {
            std::string data = "(1 ";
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

        // Failure on peekChar()
        {
            FailingStreamBuf buf;
            std::istream failingStream{&buf};
            SexpReadSerialiser serialiser{std::in_place, failingStream};
            REQUIRE_THROWS_AS(serialiser.deserialise<std::vector<int>>(), SexpException);
        }

        // Failure on getChar() inside quoted string
        {
            struct FailingStringBuf : std::streambuf
            {
                std::string data = "\"ab";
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

            FailingStringBuf buf;
            std::istream failingStream{&buf};
            SexpReadSerialiser serialiser{std::in_place, failingStream};
            REQUIRE_THROWS_AS(serialiser.deserialise<std::string>(), SexpException);
        }
    }
}

} // namespace morpheus::serialisation
