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
T xmlRoundtrip(T const& value, BinaryEncoding const encoding = BinaryEncoding::Base64)
{
    std::ostringstream oss;
    XmlWriteSerialiser writer{std::in_place, oss, encoding};
    writer.serialise(value);

    std::istringstream iss{oss.str()};
    XmlReadSerialiser reader{std::in_place, iss, encoding};
    return reader.template deserialise<T>();
}

struct NestedXmlConfig
{
    std::string name;
    std::vector<int> ids;
    std::optional<int> retries;
    std::chrono::seconds timeout{};
    std::vector<std::byte> token;
    std::optional<testing::SimpleTuple> nested;

    bool operator==(NestedXmlConfig const&) const = default;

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

TEST_CASE("XML serialisation can roundtrip standard library types across binary encodings", "[morpheus.serialisation.xml.roundtrip.adapters.std]")
{
    for (auto const encoding : {BinaryEncoding::Base64, BinaryEncoding::Hex})
    {
        REQUIRE(xmlRoundtrip(std::chrono::nanoseconds{123}, encoding) == std::chrono::nanoseconds{123});
        REQUIRE(xmlRoundtrip(std::chrono::microseconds{456}, encoding) == std::chrono::microseconds{456});
        REQUIRE(xmlRoundtrip(std::chrono::milliseconds{789}, encoding) == std::chrono::milliseconds{789});
        REQUIRE(xmlRoundtrip(std::chrono::seconds{123}, encoding) == std::chrono::seconds{123});
        REQUIRE(xmlRoundtrip(std::chrono::minutes{60}, encoding) == std::chrono::minutes{60});
        REQUIRE(xmlRoundtrip(std::chrono::hours{24}, encoding) == std::chrono::hours{24});
        REQUIRE(xmlRoundtrip(std::chrono::days{7}, encoding) == std::chrono::days{7});
        REQUIRE(xmlRoundtrip(std::chrono::weeks{52}, encoding) == std::chrono::weeks{52});
        REQUIRE(xmlRoundtrip(std::chrono::years{100}, encoding) == std::chrono::years{100});
        REQUIRE(xmlRoundtrip(std::chrono::months{12}, encoding) == std::chrono::months{12});

        using namespace conf::date;
        REQUIRE(xmlRoundtrip(day{8}, encoding) == day{8});
        REQUIRE(xmlRoundtrip(month{10}, encoding) == month{10});
        REQUIRE(xmlRoundtrip(year{1980}, encoding) == year{1980});
        REQUIRE(xmlRoundtrip(year{-44}, encoding) == year{-44});
        REQUIRE(xmlRoundtrip(weekday{3}, encoding) == weekday{3});
        REQUIRE(xmlRoundtrip(weekday_indexed{Wednesday[2]}, encoding) == weekday_indexed{Wednesday[2]});
        REQUIRE(xmlRoundtrip(weekday_last{Monday[last]}, encoding) == weekday_last{Monday[last]});
        REQUIRE(xmlRoundtrip(month_day{month{10}, day{8}}, encoding) == month_day{month{10}, day{8}});
        REQUIRE(xmlRoundtrip(month_day_last{month{10}}, encoding) == month_day_last{month{10}});
        REQUIRE(xmlRoundtrip(month_weekday{month{10}, Wednesday[2]}, encoding) == month_weekday{month{10}, Wednesday[2]});
        REQUIRE(xmlRoundtrip(month_weekday_last{month{10}, Monday[last]}, encoding) == month_weekday_last{month{10}, Monday[last]});
        REQUIRE(xmlRoundtrip(year_month{year{1980}, month{10}}, encoding) == year_month{year{1980}, month{10}});
        REQUIRE(xmlRoundtrip(year_month_day{year{1980}, month{10}, day{8}}, encoding) == year_month_day{year{1980}, month{10}, day{8}});
        REQUIRE(xmlRoundtrip(year_month_day{year{-44}, month{3}, day{15}}, encoding) == year_month_day{year{-44}, month{3}, day{15}});
        REQUIRE(xmlRoundtrip(year_month_day_last{year{1980}, month_day_last{month{10}}}, encoding) ==
                year_month_day_last{year{1980}, month_day_last{month{10}}});
        REQUIRE(xmlRoundtrip(year_month_weekday{year{1980}, month{10}, Wednesday[2]}, encoding) == year_month_weekday{year{1980}, month{10}, Wednesday[2]});
        REQUIRE(xmlRoundtrip(year_month_weekday_last{year{1980}, month{10}, Monday[last]}, encoding) ==
                year_month_weekday_last{year{1980}, month{10}, Monday[last]});

        REQUIRE(xmlRoundtrip(std::bitset<4>{"1101"}, encoding) == std::bitset<4>{"1101"});
        REQUIRE(xmlRoundtrip(conf::vt::indirect<int>{42}, encoding) == conf::vt::indirect<int>{42});
        REQUIRE(xmlRoundtrip(std::monostate{}, encoding) == std::monostate{});
        REQUIRE(xmlRoundtrip(std::optional<int>{100}, encoding) == std::optional<int>{100});
        REQUIRE(xmlRoundtrip(std::optional<int>{}, encoding) == std::optional<int>{});

        // Nested nullable roundtrip (outer null, outer present + inner null, triple nested, all present)
        {
            std::ostringstream oss;
            XmlWriter writer{oss, encoding};
            writer.beginSequence(4);
            // 0: outer null
            writer.beginNullable(true);
            writer.endNullable();
            // 1: outer present, inner null
            writer.beginNullable(false);
            writer.beginNullable(true);
            writer.endNullable();
            writer.endNullable();
            // 2: 2x present, innermost null
            writer.beginNullable(false);
            writer.beginNullable(false);
            writer.beginNullable(true);
            writer.endNullable();
            writer.endNullable();
            writer.endNullable();
            // 3: outer present, inner present (7)
            writer.beginNullable(false);
            writer.beginNullable(false);
            writer.write(std::int32_t{7});
            writer.endNullable();
            writer.endNullable();
            writer.endSequence();

            std::istringstream iss{oss.str()};
            XmlReader reader{iss, encoding};
            (void)reader.beginSequence();
            REQUIRE(reader.beginNullable() == true);
            reader.endNullable();
            REQUIRE(reader.beginNullable() == false);
            REQUIRE(reader.beginNullable() == true);
            reader.endNullable();
            reader.endNullable();
            REQUIRE(reader.beginNullable() == false);
            REQUIRE(reader.beginNullable() == false);
            REQUIRE(reader.beginNullable() == true);
            reader.endNullable();
            reader.endNullable();
            reader.endNullable();
            REQUIRE(reader.beginNullable() == false);
            REQUIRE(reader.beginNullable() == false);
            REQUIRE(reader.read<std::int32_t>() == 7);
            reader.endNullable();
            reader.endNullable();
            reader.endSequence();
        }

        // Non-XML-name composite keys roundtrip
        {
            std::ostringstream oss;
            XmlWriter writer{oss, encoding};
            writer.beginComposite();
            writer.beginValue("123 key <with>&\"'\t\n");
            writer.write(std::string("val<>&\"'"));
            writer.endValue();
            writer.beginValue("");
            writer.write(std::int32_t{99});
            writer.endValue();
            writer.endComposite();

            std::istringstream iss{oss.str()};
            XmlReader reader{iss, encoding};
            reader.beginComposite();
            reader.beginValue("123 key <with>&\"'\t\n");
            REQUIRE(reader.read<std::string>() == "val<>&\"'");
            reader.endValue();
            reader.beginValue("");
            REQUIRE(reader.read<std::int32_t>() == 99);
            reader.endValue();
            reader.endComposite();
        }

        REQUIRE(xmlRoundtrip(std::pair<int, bool>{50, true}, encoding) == std::pair<int, bool>{50, true});
        REQUIRE(xmlRoundtrip(std::tuple<int, bool, std::string>{75, true, "Example"}, encoding) == std::tuple<int, bool, std::string>{75, true, "Example"});
        REQUIRE(xmlRoundtrip(std::string("Hello"), encoding) == std::string("Hello"));
        REQUIRE(xmlRoundtrip(std::string(""), encoding) == std::string(""));
        REQUIRE(xmlRoundtrip(std::string("  spaces & <tags> \"quotes\" 'apos' \n\t  "), encoding) == std::string("  spaces & <tags> \"quotes\" 'apos' \n\t  "));
        std::string const controlStr{"\r\t\n\x7F", 4};
        REQUIRE(xmlRoundtrip(controlStr, encoding) == controlStr);
        REQUIRE(*xmlRoundtrip(std::make_unique<int>(123), encoding) == 123);
        REQUIRE(xmlRoundtrip(std::vector<int>{}, encoding) == std::vector<int>{});
        REQUIRE(xmlRoundtrip(std::vector<int>{1, 2, 3, 4, 5}, encoding) == std::vector<int>{1, 2, 3, 4, 5});
        REQUIRE(xmlRoundtrip(
                    std::vector<std::vector<int>>{
                        {1, 2},
                        {},
                        {3}
        },
                    encoding) == std::vector<std::vector<int>>{{1, 2}, {}, {3}});
        REQUIRE(xmlRoundtrip(
                    std::map<int, std::string>{
                        {1, "a"},
                        {2, "b"}
        },
                    encoding) == std::map<int, std::string>{{1, "a"}, {2, "b"}});
        REQUIRE(xmlRoundtrip(std::variant<int, bool, std::string>{true}, encoding) == std::variant<int, bool, std::string>{true});
        REQUIRE(xmlRoundtrip(std::vector<std::byte>{}, encoding) == std::vector<std::byte>{});
        REQUIRE(xmlRoundtrip(std::vector<std::byte>{std::byte{0x0A}, std::byte{0x14}, std::byte{0xFF}}, encoding) ==
                std::vector<std::byte>{std::byte{0x0A}, std::byte{0x14}, std::byte{0xFF}});
    }
}

TEST_CASE("XML serialisation can roundtrip Boost and nested composite types", "[morpheus.serialisation.xml.roundtrip.adapters.boost]")
{
    auto const values = std::vector{1, 2, 3, 4, 5};
    constexpr boost::uuids::uuid uuid{
        {0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10}
    };
    NestedXmlConfig config;
    config.name = "Morpheus <Engine> & \"Friends\"";
    config.ids = {1, 2, 3};
    config.retries = std::nullopt;
    config.timeout = std::chrono::seconds{30};
    config.token = {std::byte{0x0A}, std::byte{0x14}, std::byte{0x1E}};
    config.nested = testing::SimpleTuple{
        7, true, {std::byte{1}, std::byte{2}}
    };

    NestedXmlConfig const emptyConfig{"", {}, 5, std::chrono::seconds{0}, {}, std::nullopt};

    for (auto const encoding : {BinaryEncoding::Base64, BinaryEncoding::Hex})
    {
        REQUIRE(xmlRoundtrip(boost::circular_buffer<int>{values.begin(), values.end()}, encoding) == boost::circular_buffer<int>{values.begin(), values.end()});
        REQUIRE(xmlRoundtrip(boost::dynamic_bitset<>{"1101"}, encoding) == boost::dynamic_bitset<>{"1101"});
        REQUIRE(xmlRoundtrip(uuid, encoding) == uuid);
        REQUIRE(xmlRoundtrip(boost::uuids::uuid{}, encoding) == boost::uuids::uuid{});
        REQUIRE(xmlRoundtrip(config, encoding) == config);
        REQUIRE(xmlRoundtrip(emptyConfig, encoding) == emptyConfig);
        REQUIRE(config != emptyConfig);
    }
}

} // namespace morpheus::serialisation
