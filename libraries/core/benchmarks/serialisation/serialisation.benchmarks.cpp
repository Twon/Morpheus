#include "morpheus/core/conformance/print.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"

#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace morpheus::serialisation::benchmarks
{

namespace
{

// Schema modelled after fraillt/cpp_serializers_benchmark (issue #131):
// Color enum, Vec3, Weapon, and Monster with inventory bytes, weapons, equipped weapon, and path.
struct Vec3
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    bool operator==(Vec3 const&) const = default;

    template <concepts::WriteSerialiser Serialiser>
    void serialise(Serialiser& s) const
    {
        s.serialise("x", x);
        s.serialise("y", y);
        s.serialise("z", z);
    }

    template <concepts::ReadSerialiser Serialiser>
    void deserialise(Serialiser& s)
    {
        x = s.template deserialise<float>("x");
        y = s.template deserialise<float>("y");
        z = s.template deserialise<float>("z");
    }
};

struct Weapon
{
    std::string name;
    std::int16_t damage = 0;

    bool operator==(Weapon const&) const = default;

    template <concepts::WriteSerialiser Serialiser>
    void serialise(Serialiser& s) const
    {
        s.serialise("name", name);
        s.serialise("damage", damage);
    }

    template <concepts::ReadSerialiser Serialiser>
    void deserialise(Serialiser& s)
    {
        name = s.template deserialise<std::string>("name");
        damage = s.template deserialise<std::int16_t>("damage");
    }
};

struct Monster
{
    Vec3 pos;
    std::int16_t mana = 0;
    std::int16_t hp = 0;
    std::string name;
    std::vector<std::byte> inventory;
    std::uint8_t color = 0;
    std::vector<Weapon> weapons;
    Weapon equipped;
    std::vector<Vec3> path;

    bool operator==(Monster const&) const = default;

    template <concepts::WriteSerialiser Serialiser>
    void serialise(Serialiser& s) const
    {
        s.serialise("pos", pos);
        s.serialise("mana", mana);
        s.serialise("hp", hp);
        s.serialise("name", name);
        s.serialise("inventory", inventory);
        s.serialise("color", color);
        s.serialise("weapons", weapons);
        s.serialise("equipped", equipped);
        s.serialise("path", path);
    }

    template <concepts::ReadSerialiser Serialiser>
    void deserialise(Serialiser& s)
    {
        pos = s.template deserialise<Vec3>("pos");
        mana = s.template deserialise<std::int16_t>("mana");
        hp = s.template deserialise<std::int16_t>("hp");
        name = s.template deserialise<std::string>("name");
        inventory = s.template deserialise<std::vector<std::byte>>("inventory");
        color = s.template deserialise<std::uint8_t>("color");
        weapons = s.template deserialise<std::vector<Weapon>>("weapons");
        equipped = s.template deserialise<Weapon>("equipped");
        path = s.template deserialise<std::vector<Vec3>>("path");
    }
};

Monster makeSampleMonster()
{
    Monster m;
    m.pos = {1.0f, 2.0f, 3.0f};
    m.mana = 200;
    m.hp = 1000;
    m.name = "Orc";
    m.inventory.reserve(10);
    for (std::uint8_t i = 0; i < 10; ++i)
        m.inventory.push_back(static_cast<std::byte>(i));
    m.color = 2;
    m.weapons = {
        {"Sword", 3},
        {  "Axe", 5}
    };
    m.equipped = {"Axe", 5};
    m.path = {
        {1.0f, 2.0f, 3.0f},
        {4.0f, 5.0f, 6.0f}
    };
    return m;
}

template <concepts::WriteSerialiser WriteS, concepts::ReadSerialiser ReadS, typename... Args>
void benchmarkFormat(std::string const& label, Monster const& monster, Args... extraArgs)
{
    std::string encoded;
    {
        std::ostringstream oss;
        WriteS writer{std::in_place, oss, extraArgs...};
        writer.serialise(monster);
        encoded = oss.str();
    }
    {
        std::istringstream iss{encoded};
        ReadS reader{std::in_place, iss, extraArgs...};
        REQUIRE(reader.template deserialise<Monster>() == monster);
    }

    conf::print::print("{} payload size: {} bytes\n", label, encoded.size());

    BENCHMARK(label + " serialise")
    {
        std::ostringstream oss;
        WriteS writer{std::in_place, oss, extraArgs...};
        writer.serialise(monster);
        return oss.str().size();
    };

    BENCHMARK(label + " deserialise")
    {
        std::istringstream iss{encoded};
        ReadS reader{std::in_place, iss, extraArgs...};
        return reader.template deserialise<Monster>();
    };
}

} // namespace

TEST_CASE("Serialisation benchmarks (Monster schema)", "[morpheus.serialisation.benchmarks]")
{
    auto const monster = makeSampleMonster();

    benchmarkFormat<BinaryWriteSerialiser, BinaryReadSerialiser>("Binary", monster);
    benchmarkFormat<MsgPackWriteSerialiser, MsgPackReadSerialiser>("MsgPack", monster);
    benchmarkFormat<JsonWriteSerialiser, JsonReadSerialiser>("Json", monster);
    benchmarkFormat<TextWriteSerialiser, TextReadSerialiser>("Text(Compact)", monster, TextFormat::Compact);
    benchmarkFormat<TextWriteSerialiser, TextReadSerialiser>("Text(Indented)", monster, TextFormat::Indented);
    benchmarkFormat<TextWriteSerialiser, TextReadSerialiser>("Text(Tree)", monster, TextFormat::Tree);
    benchmarkFormat<SexpWriteSerialiser, SexpReadSerialiser>("Sexp", monster);
    benchmarkFormat<XmlWriteSerialiser, XmlReadSerialiser>("Xml", monster);
    benchmarkFormat<YamlWriteSerialiser, YamlReadSerialiser>("Yaml", monster);
}

} // namespace morpheus::serialisation::benchmarks
