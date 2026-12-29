#include "morpheus/core/conformance/value_types.hpp"
#include "morpheus/core/serialisation/adapters/aggregate.hpp"
#include "morpheus/core/serialisation/adapters/boost/circular_buffer.hpp"
#include "morpheus/core/serialisation/adapters/boost/dynamic_bitset.hpp"
#include "morpheus/core/serialisation/adapters/boost/uuid.hpp"
#include "morpheus/core/serialisation/adapters/hex.hpp"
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
#include <map>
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
T yamlRoundtrip(T const& value, BinaryEncoding const encoding = BinaryEncoding::Base64)
{
    std::ostringstream oss;
    YamlWriteSerialiser writer{std::in_place, oss, encoding};
    writer.serialise(value);

    std::istringstream iss{oss.str()};
    YamlReadSerialiser reader{std::in_place, iss, encoding};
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

TEST_CASE("YAML serialisation roundtrips standard library and Boost types", "[morpheus.serialisation.yaml.roundtrip.adapters]")
{
    for (auto const encoding : {BinaryEncoding::Base64, BinaryEncoding::Hex})
    {
        REQUIRE(yamlRoundtrip(std::chrono::nanoseconds{123}, encoding) == std::chrono::nanoseconds{123});
        REQUIRE(yamlRoundtrip(std::chrono::microseconds{456}, encoding) == std::chrono::microseconds{456});
        REQUIRE(yamlRoundtrip(std::chrono::milliseconds{789}, encoding) == std::chrono::milliseconds{789});
        REQUIRE(yamlRoundtrip(std::chrono::seconds{123}, encoding) == std::chrono::seconds{123});
        REQUIRE(yamlRoundtrip(std::chrono::minutes{60}, encoding) == std::chrono::minutes{60});
        REQUIRE(yamlRoundtrip(std::chrono::hours{24}, encoding) == std::chrono::hours{24});
        REQUIRE(yamlRoundtrip(std::chrono::days{7}, encoding) == std::chrono::days{7});
        REQUIRE(yamlRoundtrip(std::chrono::weeks{52}, encoding) == std::chrono::weeks{52});
        REQUIRE(yamlRoundtrip(std::chrono::years{100}, encoding) == std::chrono::years{100});
        REQUIRE(yamlRoundtrip(std::chrono::months{12}, encoding) == std::chrono::months{12});

        using namespace conf::date;
        REQUIRE(yamlRoundtrip(day{8}, encoding) == day{8});
        REQUIRE(yamlRoundtrip(month{10}, encoding) == month{10});
        REQUIRE(yamlRoundtrip(year{1980}, encoding) == year{1980});
        REQUIRE(yamlRoundtrip(year{-44}, encoding) == year{-44});
        REQUIRE(yamlRoundtrip(weekday{3}, encoding) == weekday{3});
        REQUIRE(yamlRoundtrip(weekday_indexed{Wednesday[2]}, encoding) == weekday_indexed{Wednesday[2]});
        REQUIRE(yamlRoundtrip(weekday_last{Monday[last]}, encoding) == weekday_last{Monday[last]});
        REQUIRE(yamlRoundtrip(month_day{month{10}, day{8}}, encoding) == month_day{month{10}, day{8}});
        REQUIRE(yamlRoundtrip(month_day_last{month{10}}, encoding) == month_day_last{month{10}});
        REQUIRE(yamlRoundtrip(month_weekday{month{10}, Wednesday[2]}, encoding) == month_weekday{month{10}, Wednesday[2]});
        REQUIRE(yamlRoundtrip(month_weekday_last{month{10}, Monday[last]}, encoding) == month_weekday_last{month{10}, Monday[last]});
        REQUIRE(yamlRoundtrip(year_month{year{1980}, month{10}}, encoding) == year_month{year{1980}, month{10}});
        REQUIRE(yamlRoundtrip(year_month_day{year{1980}, month{10}, day{8}}, encoding) == year_month_day{year{1980}, month{10}, day{8}});
        REQUIRE(yamlRoundtrip(year_month_day{year{-44}, month{3}, day{15}}, encoding) == year_month_day{year{-44}, month{3}, day{15}});
        REQUIRE(yamlRoundtrip(year_month_day_last{year{1980}, month_day_last{month{10}}}, encoding) ==
                year_month_day_last{year{1980}, month_day_last{month{10}}});
        REQUIRE(yamlRoundtrip(year_month_weekday{year{1980}, month{10}, Wednesday[2]}, encoding) == year_month_weekday{year{1980}, month{10}, Wednesday[2]});
        REQUIRE(yamlRoundtrip(year_month_weekday_last{year{1980}, month{10}, Monday[last]}, encoding) ==
                year_month_weekday_last{year{1980}, month{10}, Monday[last]});

        REQUIRE(yamlRoundtrip(std::bitset<4>{"1101"}, encoding) == std::bitset<4>{"1101"});
        REQUIRE(yamlRoundtrip(conf::vt::indirect<int>{42}, encoding) == conf::vt::indirect<int>{42});
        REQUIRE(yamlRoundtrip(std::monostate{}, encoding) == std::monostate{});
        REQUIRE(yamlRoundtrip(std::optional<int>{100}, encoding) == std::optional<int>{100});
        REQUIRE(yamlRoundtrip(std::optional<int>{}, encoding) == std::optional<int>{});

        auto const p = std::make_pair(std::string("key"), 42);
        REQUIRE(yamlRoundtrip(p, encoding) == p);

        auto const t = std::make_tuple(1, std::string("two"), 3.5);
        REQUIRE(yamlRoundtrip(t, encoding) == t);

        auto const up = yamlRoundtrip(std::make_unique<int>(99), encoding);
        REQUIRE((up != nullptr && *up == 99));
        REQUIRE(yamlRoundtrip(std::unique_ptr<int>{}, encoding) == nullptr);

        using Var = std::variant<int, std::string, double>;
        REQUIRE(yamlRoundtrip(Var{42}, encoding) == Var{42});
        REQUIRE(yamlRoundtrip(Var{std::string("hello")}, encoding) == Var{std::string("hello")});

        std::map<std::string, int> const m{
            {"alpha", 1},
            { "beta", 2}
        };
        REQUIRE(yamlRoundtrip(m, encoding) == m);

        boost::circular_buffer<int> cb(3);
        cb.push_back(10);
        cb.push_back(20);
        REQUIRE(yamlRoundtrip(cb, encoding) == cb);

        boost::dynamic_bitset<> const dbs{std::string("10110")};
        REQUIRE(yamlRoundtrip(dbs, encoding) == dbs);

        boost::uuids::uuid const uuid{
            {0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF, 0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF}
        };
        REQUIRE(yamlRoundtrip(uuid, encoding) == uuid);

        // Nested nullable roundtrip (outer null, outer present + inner null, triple nested, both present)
        {
            std::ostringstream oss;
            YamlWriter writer{oss, encoding};
            writer.beginSequence(4);
            // 0: outer null
            writer.beginNullable(true);
            writer.endNullable();
            // 1: outer present, inner null
            writer.beginNullable(false);
            writer.beginNullable(true);
            writer.endNullable();
            writer.endNullable();
            // 2: 2 levels present, innermost null
            writer.beginNullable(false);
            writer.beginNullable(false);
            writer.beginNullable(true);
            writer.endNullable();
            writer.endNullable();
            writer.endNullable();
            // 3: both present (7)
            writer.beginNullable(false);
            writer.beginNullable(false);
            writer.write(std::int32_t{7});
            writer.endNullable();
            writer.endNullable();
            writer.endSequence();

            std::istringstream iss{oss.str()};
            YamlReader reader{iss, encoding};
            REQUIRE(reader.beginSequence() == 4U);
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
    }
}

TEST_CASE("YAML serialisation roundtrips nested composite configurations", "[morpheus.serialisation.yaml.roundtrip.composite]")
{
    NestedConfig const populated{
        .name = "engine:core \"v1\"\nline2",
        .ids = {1, 2, 3},
        .retries = 5,
        .timeout = std::chrono::seconds{30},
        .token = {std::byte{0xDE}, std::byte{0xAD}, std::byte{0xBE}, std::byte{0xEF}},
        .nested = testing::SimpleTuple{42, true, {std::byte{0x01}, std::byte{0x02}}}
    };

    NestedConfig const sparse{.name = "", .ids = {}, .retries = std::nullopt, .timeout = std::chrono::seconds{0}, .token = {}, .nested = std::nullopt};

    for (auto const encoding : {BinaryEncoding::Base64, BinaryEncoding::Hex})
    {
        REQUIRE(yamlRoundtrip(populated, encoding) == populated);
        REQUIRE(yamlRoundtrip(sparse, encoding) == sparse);
    }
}

} // namespace morpheus::serialisation
