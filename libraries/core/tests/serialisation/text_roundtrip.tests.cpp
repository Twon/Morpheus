#include "morpheus/core/conformance/value_types.hpp"
#include "morpheus/core/serialisation/adapters/aggregate.hpp"
#include "morpheus/core/serialisation/adapters/boost/circular_buffer.hpp"
#include "morpheus/core/serialisation/adapters/boost/dynamic_bitset.hpp"
#include "morpheus/core/serialisation/adapters/boost/uuid.hpp"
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
#include "morpheus/core/serialisation/serialisers.hpp"
#include "morpheus/serialisation/types/simple_tuple.hpp"

#include <boost/uuid/uuid.hpp>
#include <catch2/catch_test_macros.hpp>

#include <bitset>
#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace morpheus::serialisation
{

namespace
{

template <typename T>
T textRoundtrip(T const& value, TextFormat const format, BinaryEncoding const encoding = BinaryEncoding::Base64)
{
    std::ostringstream oss;
    TextWriteSerialiser writer{std::in_place, oss, format, encoding};
    writer.serialise(value);

    std::istringstream iss{oss.str()};
    TextReadSerialiser reader{std::in_place, iss, format, encoding};
    return reader.template deserialise<T>();
}

struct NestedConfig
{
    std::string name;
    std::vector<int> ids;
    std::optional<int> retries;
    std::chrono::seconds timeout{};
    std::vector<std::byte> token;
    std::optional<testing::SimpleTuple> nested;

    bool operator==(NestedConfig const&) const = default;

    template <concepts::WriteSerialiser Serialiser>
    void serialise(Serialiser& s) const
    {
        s.serialise("name", name);
        s.serialise("ids", ids);
        s.serialise("retries", retries);
        s.serialise("timeout", timeout);
        s.serialise("token", token);
        s.serialise("nested", nested);
    }

    template <concepts::ReadSerialiser Serialiser>
    void deserialise(Serialiser& s)
    {
        name = s.template deserialise<decltype(name)>("name");
        ids = s.template deserialise<decltype(ids)>("ids");
        retries = s.template deserialise<decltype(retries)>("retries");
        timeout = s.template deserialise<decltype(timeout)>("timeout");
        token = s.template deserialise<decltype(token)>("token");
        nested = s.template deserialise<decltype(nested)>("nested");
    }
};

} // namespace

TEST_CASE("Text serialisation can roundtrip standard library types across all modes", "[morpheus.serialisation.text.roundtrip.adapters.std]")
{
    for (auto const format : {TextFormat::Compact, TextFormat::Indented, TextFormat::Tree})
    {
        for (auto const encoding : {BinaryEncoding::Base64, BinaryEncoding::Hex})
        {
            REQUIRE(textRoundtrip(std::chrono::nanoseconds{123}, format, encoding) == std::chrono::nanoseconds{123});
            REQUIRE(textRoundtrip(std::chrono::microseconds{456}, format, encoding) == std::chrono::microseconds{456});
            REQUIRE(textRoundtrip(std::chrono::milliseconds{789}, format, encoding) == std::chrono::milliseconds{789});
            REQUIRE(textRoundtrip(std::chrono::seconds{123}, format, encoding) == std::chrono::seconds{123});
            REQUIRE(textRoundtrip(std::chrono::minutes{60}, format, encoding) == std::chrono::minutes{60});
            REQUIRE(textRoundtrip(std::chrono::hours{24}, format, encoding) == std::chrono::hours{24});
            REQUIRE(textRoundtrip(std::chrono::days{7}, format, encoding) == std::chrono::days{7});
            REQUIRE(textRoundtrip(std::chrono::weeks{52}, format, encoding) == std::chrono::weeks{52});
            REQUIRE(textRoundtrip(std::chrono::years{100}, format, encoding) == std::chrono::years{100});
            REQUIRE(textRoundtrip(std::chrono::months{12}, format, encoding) == std::chrono::months{12});

            using namespace conf::date;
            REQUIRE(textRoundtrip(day{8}, format, encoding) == day{8});
            REQUIRE(textRoundtrip(month{10}, format, encoding) == month{10});
            REQUIRE(textRoundtrip(year{1980}, format, encoding) == year{1980});
            REQUIRE(textRoundtrip(year{-44}, format, encoding) == year{-44});
            REQUIRE(textRoundtrip(weekday{3}, format, encoding) == weekday{3});
            REQUIRE(textRoundtrip(weekday_indexed{Wednesday[2]}, format, encoding) == weekday_indexed{Wednesday[2]});
            REQUIRE(textRoundtrip(weekday_last{Monday[last]}, format, encoding) == weekday_last{Monday[last]});
            REQUIRE(textRoundtrip(month_day{month{10}, day{8}}, format, encoding) == month_day{month{10}, day{8}});
            REQUIRE(textRoundtrip(month_day_last{month{10}}, format, encoding) == month_day_last{month{10}});
            REQUIRE(textRoundtrip(month_weekday{month{10}, Wednesday[2]}, format, encoding) == month_weekday{month{10}, Wednesday[2]});
            REQUIRE(textRoundtrip(month_weekday_last{month{10}, Monday[last]}, format, encoding) == month_weekday_last{month{10}, Monday[last]});
            REQUIRE(textRoundtrip(year_month{year{1980}, month{10}}, format, encoding) == year_month{year{1980}, month{10}});
            REQUIRE(textRoundtrip(year_month_day{year{1980}, month{10}, day{8}}, format, encoding) == year_month_day{year{1980}, month{10}, day{8}});
            REQUIRE(textRoundtrip(year_month_day{year{-44}, month{3}, day{15}}, format, encoding) == year_month_day{year{-44}, month{3}, day{15}});
            REQUIRE(textRoundtrip(year_month_day_last{year{1980}, month_day_last{month{10}}}, format, encoding) ==
                    year_month_day_last{year{1980}, month_day_last{month{10}}});
            REQUIRE(textRoundtrip(year_month_weekday{year{1980}, month{10}, Wednesday[2]}, format, encoding) ==
                    year_month_weekday{year{1980}, month{10}, Wednesday[2]});
            REQUIRE(textRoundtrip(year_month_weekday_last{year{1980}, month{10}, Monday[last]}, format, encoding) ==
                    year_month_weekday_last{year{1980}, month{10}, Monday[last]});

            REQUIRE(textRoundtrip(std::bitset<4>{"1101"}, format, encoding) == std::bitset<4>{"1101"});
            REQUIRE(textRoundtrip(conf::vt::indirect<int>{42}, format, encoding) == conf::vt::indirect<int>{42});
            REQUIRE(textRoundtrip(std::monostate{}, format, encoding) == std::monostate{});
            REQUIRE(textRoundtrip(std::optional<int>{100}, format, encoding) == std::optional<int>{100});
            REQUIRE(textRoundtrip(std::optional<int>{}, format, encoding) == std::optional<int>{});

            // Nested nullable roundtrip (outer null, outer present + inner null, both present) at root and inside sequence
            {
                std::ostringstream oss;
                TextWriter writer{oss, format, encoding};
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

                std::istringstream iss{oss.str()};
                TextReader reader{iss, format, encoding};
                (void)reader.beginSequence();
                REQUIRE(reader.beginNullable() == true);
                reader.endNullable();
                REQUIRE(reader.beginNullable() == false);
                REQUIRE(reader.beginNullable() == true);
                reader.endNullable();
                reader.endNullable();
                REQUIRE(reader.beginNullable() == false);
                REQUIRE(reader.beginNullable() == false);
                REQUIRE(reader.read<std::int32_t>() == 7);
                reader.endNullable();
                reader.endNullable();
                reader.endSequence();
            }
            {
                std::ostringstream oss;
                TextWriter writer{oss, format, encoding};
                writer.beginNullable(false);
                writer.beginNullable(true);
                writer.endNullable();
                writer.endNullable();

                std::istringstream iss{oss.str()};
                TextReader reader{iss, format, encoding};
                REQUIRE(reader.beginNullable() == false);
                REQUIRE(reader.beginNullable() == true);
                reader.endNullable();
                reader.endNullable();
            }
            REQUIRE(textRoundtrip(std::pair<int, bool>{50, true}, format, encoding) == std::pair<int, bool>{50, true});
            REQUIRE(textRoundtrip(std::tuple<int, bool, std::string>{75, true, "Example"}, format, encoding) ==
                    std::tuple<int, bool, std::string>{75, true, "Example"});
            REQUIRE(textRoundtrip(std::string("Hello"), format, encoding) == std::string("Hello"));
            REQUIRE(textRoundtrip(std::string(""), format, encoding) == std::string(""));
            REQUIRE(textRoundtrip(std::string("line1\nline2\t\"quoted\"\\slash"), format, encoding) == std::string("line1\nline2\t\"quoted\"\\slash"));
            std::string const controlStr{"\r\0\x01\x1F\x7F", 5};
            REQUIRE(textRoundtrip(controlStr, format, encoding) == controlStr);
            REQUIRE(*textRoundtrip(std::make_unique<int>(123), format, encoding) == 123);
            REQUIRE(textRoundtrip(std::vector<int>{}, format, encoding) == std::vector<int>{});
            REQUIRE(textRoundtrip(std::vector<int>{1, 2, 3, 4, 5}, format, encoding) == std::vector<int>{1, 2, 3, 4, 5});
            REQUIRE(textRoundtrip(
                        std::map<int, std::string>{
                            {1, "a"},
                            {2, "b"}
            },
                        format,
                        encoding) == std::map<int, std::string>{{1, "a"}, {2, "b"}});
            REQUIRE(textRoundtrip(std::variant<int, bool, std::string>{true}, format, encoding) == std::variant<int, bool, std::string>{true});
            REQUIRE(textRoundtrip(std::vector<std::byte>{}, format, encoding) == std::vector<std::byte>{});
            REQUIRE(textRoundtrip(std::vector<std::byte>{std::byte{0x0A}, std::byte{0x14}, std::byte{0xFF}}, format, encoding) ==
                    std::vector<std::byte>{std::byte{0x0A}, std::byte{0x14}, std::byte{0xFF}});
        }
    }
}

TEST_CASE("Text serialisation can roundtrip Boost and nested composite types across all modes", "[morpheus.serialisation.text.roundtrip.adapters.boost]")
{
    auto const values = std::vector{1, 2, 3, 4, 5};
    constexpr boost::uuids::uuid uuid{
        {0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10}
    };
    NestedConfig const config{
        "Morpheus Engine",
        {1, 2, 3},
        std::nullopt,
        std::chrono::seconds{30},
        {std::byte{0x0A}, std::byte{0x14}, std::byte{0x1E}},
        testing::SimpleTuple{7, true, {std::byte{1}, std::byte{2}}}
    };

    NestedConfig const emptyConfig{"", {}, 5, std::chrono::seconds{0}, {}, std::nullopt};

    for (auto const format : {TextFormat::Compact, TextFormat::Indented, TextFormat::Tree})
    {
        for (auto const encoding : {BinaryEncoding::Base64, BinaryEncoding::Hex})
        {
            REQUIRE(textRoundtrip(boost::circular_buffer<int>{values.begin(), values.end()}, format, encoding) ==
                    boost::circular_buffer<int>{values.begin(), values.end()});
            REQUIRE(textRoundtrip(boost::dynamic_bitset<>{"1101"}, format, encoding) == boost::dynamic_bitset<>{"1101"});
            REQUIRE(textRoundtrip(uuid, format, encoding) == uuid);
            REQUIRE(textRoundtrip(boost::uuids::uuid{}, format, encoding) == boost::uuids::uuid{});
            REQUIRE(textRoundtrip(config, format, encoding) == config);
            REQUIRE(textRoundtrip(emptyConfig, format, encoding) == emptyConfig);
            REQUIRE(config != emptyConfig);
        }
    }
}

} // namespace morpheus::serialisation
