#include "morpheus/core/serialisation/binary_reader.hpp"
#include "morpheus/core/serialisation/binary_writer.hpp"
#include "morpheus/core/serialisation/concepts/hexable.hpp"
#include "morpheus/core/serialisation/concepts/read_serialiser.hpp"
#include "morpheus/core/serialisation/concepts/reader.hpp"
#include "morpheus/core/serialisation/concepts/reader_archetype.hpp"
#include "morpheus/core/serialisation/concepts/write_serialiser.hpp"
#include "morpheus/core/serialisation/concepts/writer.hpp"
#include "morpheus/core/serialisation/concepts/writer_archetype.hpp"
#include "morpheus/core/serialisation/json_reader.hpp"
#include "morpheus/core/serialisation/json_writer.hpp"
#include "morpheus/core/serialisation/mock/reader.hpp"
#include "morpheus/core/serialisation/mock/serialisers.hpp"
#include "morpheus/core/serialisation/mock/writer.hpp"
#include "morpheus/core/serialisation/msgpack_reader.hpp"
#include "morpheus/core/serialisation/msgpack_writer.hpp"
#include "morpheus/core/serialisation/read_serialiser.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"
#include "morpheus/core/serialisation/sexp_reader.hpp"
#include "morpheus/core/serialisation/sexp_writer.hpp"
#include "morpheus/core/serialisation/text_reader.hpp"
#include "morpheus/core/serialisation/text_writer.hpp"
#include "morpheus/core/serialisation/xml_reader.hpp"
#include "morpheus/core/serialisation/xml_writer.hpp"
#include "morpheus/core/serialisation/yaml_reader.hpp"
#include "morpheus/core/serialisation/yaml_writer.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>

using namespace Catch;

namespace morpheus::serialisation
{
TEST_CASE("Verify serialisation concepts", "[morpheus.serialisation.concepts.hexable]")
{
    STATIC_REQUIRE(concepts::Hexable<std::byte>);
    STATIC_REQUIRE(concepts::Hexable<std::int8_t>);
    STATIC_REQUIRE(concepts::Hexable<std::int16_t>);
    STATIC_REQUIRE(concepts::Hexable<std::int32_t>);
    STATIC_REQUIRE(concepts::Hexable<std::int64_t>);
    STATIC_REQUIRE(concepts::Hexable<std::uint8_t>);
    STATIC_REQUIRE(concepts::Hexable<std::uint16_t>);
    STATIC_REQUIRE(concepts::Hexable<std::uint32_t>);
    STATIC_REQUIRE(concepts::Hexable<std::uint64_t>);
    STATIC_REQUIRE(!concepts::Hexable<float>);
    STATIC_REQUIRE(!concepts::Hexable<double>);
}

TEST_CASE("Verify serialisation concepts", "[morpheus.serialisation.concepts.reader_writer]")
{
    STATIC_REQUIRE(concepts::Reader<concepts::ReaderArchetype>);
    STATIC_REQUIRE(concepts::Writer<concepts::WriterArchetype>);

    STATIC_REQUIRE(concepts::ReadSerialiser<ReadSerialiser<concepts::ReaderArchetype>>);
    STATIC_REQUIRE(concepts::WriteSerialiser<WriteSerialiser<concepts::WriterArchetype>>);

    STATIC_REQUIRE(concepts::Reader<BinaryReader>);
    STATIC_REQUIRE(concepts::Writer<BinaryWriter>);
    STATIC_REQUIRE(concepts::ReadSerialiser<BinaryReadSerialiser>);
    STATIC_REQUIRE(concepts::WriteSerialiser<BinaryWriteSerialiser>);

    STATIC_REQUIRE(concepts::Reader<JsonReader>);
    STATIC_REQUIRE(concepts::Writer<JsonWriter>);
    STATIC_REQUIRE(concepts::ReadSerialiser<JsonReadSerialiser>);
    STATIC_REQUIRE(concepts::WriteSerialiser<JsonWriteSerialiser>);

    STATIC_REQUIRE(concepts::Reader<MsgPackReader>);
    STATIC_REQUIRE(concepts::Writer<MsgPackWriter>);
    STATIC_REQUIRE(concepts::ReadSerialiser<MsgPackReadSerialiser>);
    STATIC_REQUIRE(concepts::WriteSerialiser<MsgPackWriteSerialiser>);

    STATIC_REQUIRE(concepts::Reader<TextReader>);
    STATIC_REQUIRE(concepts::Writer<TextWriter>);
    STATIC_REQUIRE(concepts::ReadSerialiser<TextReadSerialiser>);
    STATIC_REQUIRE(concepts::WriteSerialiser<TextWriteSerialiser>);

    STATIC_REQUIRE(concepts::Reader<SexpReader>);
    STATIC_REQUIRE(concepts::Writer<SexpWriter>);
    STATIC_REQUIRE(concepts::ReadSerialiser<SexpReadSerialiser>);
    STATIC_REQUIRE(concepts::WriteSerialiser<SexpWriteSerialiser>);

    STATIC_REQUIRE(concepts::Reader<XmlReader>);
    STATIC_REQUIRE(concepts::Writer<XmlWriter>);
    STATIC_REQUIRE(concepts::ReadSerialiser<XmlReadSerialiser>);
    STATIC_REQUIRE(concepts::WriteSerialiser<XmlWriteSerialiser>);

    STATIC_REQUIRE(concepts::Reader<YamlReader>);
    STATIC_REQUIRE(concepts::Writer<YamlWriter>);
    STATIC_REQUIRE(concepts::ReadSerialiser<YamlReadSerialiser>);
    STATIC_REQUIRE(concepts::WriteSerialiser<YamlWriteSerialiser>);
}

TEST_CASE("Verify serialisation mocks adhere to concepts", "[morpheus.serialisation.concepts.mocks]")
{
    STATIC_REQUIRE(concepts::Reader<mock::Reader<>>);
    STATIC_REQUIRE(concepts::Writer<mock::Writer>);

    STATIC_REQUIRE(concepts::ReadSerialiser<MockedReadSerialiser<>>);
    STATIC_REQUIRE(concepts::WriteSerialiser<MockedWriteSerialiser>);
}

} // namespace morpheus::serialisation
