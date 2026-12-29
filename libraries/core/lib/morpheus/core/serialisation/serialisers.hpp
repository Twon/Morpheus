#pragma once

#include "morpheus/core/base/platform.hpp"
#include "morpheus/core/serialisation/binary_reader.hpp"
#include "morpheus/core/serialisation/binary_writer.hpp"
#include "morpheus/core/serialisation/json_reader.hpp"
#include "morpheus/core/serialisation/json_writer.hpp"
#include "morpheus/core/serialisation/msgpack_reader.hpp"
#include "morpheus/core/serialisation/msgpack_writer.hpp"
#include "morpheus/core/serialisation/read_serialiser.hpp"
#include "morpheus/core/serialisation/serialise.hpp"
#include "morpheus/core/serialisation/sexp_reader.hpp"
#include "morpheus/core/serialisation/sexp_writer.hpp"
#include "morpheus/core/serialisation/text_reader.hpp"
#include "morpheus/core/serialisation/text_writer.hpp"
#include "morpheus/core/serialisation/write_serialiser.hpp"
#include "morpheus/core/serialisation/xml_reader.hpp"
#include "morpheus/core/serialisation/xml_writer.hpp"
#include "morpheus/core/serialisation/yaml_reader.hpp"
#include "morpheus/core/serialisation/yaml_writer.hpp"

namespace morpheus::serialisation
{

using BinaryWriteSerialiser = WriteSerialiser<BinaryWriter>;
using BinaryReadSerialiser = ReadSerialiser<BinaryReader>;

using JsonWriteSerialiser = WriteSerialiser<JsonWriter>;
using JsonReadSerialiser = ReadSerialiser<JsonReader>;

using MsgPackWriteSerialiser = WriteSerialiser<MsgPackWriter>;
using MsgPackReadSerialiser = ReadSerialiser<MsgPackReader>;

using TextWriteSerialiser = WriteSerialiser<TextWriter>;
using TextReadSerialiser = ReadSerialiser<TextReader>;

using SexpWriteSerialiser = WriteSerialiser<SexpWriter>;
using SexpReadSerialiser = ReadSerialiser<SexpReader>;

using XmlWriteSerialiser = WriteSerialiser<XmlWriter>;
using XmlReadSerialiser = ReadSerialiser<XmlReader>;

using YamlWriteSerialiser = WriteSerialiser<YamlWriter>;
using YamlReadSerialiser = ReadSerialiser<YamlReader>;

} // namespace morpheus::serialisation
