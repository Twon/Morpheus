# Serialisation

The Morpheus serialisation framework provides a unified, extensible interface for converting C++ objects to and from various data formats. A key design principle is **extensibility**, allowing the framework to support a diverse range of formats while maintaining a consistent user-facing API.

Currently, the framework supports:
*   **Binary**: A high-performance, compact raw byte format for storage and transmission.
*   **MessagePack (MsgPack)**: A self-describing, cross-language compact binary format (big-endian wire encoding).
*   **JSON**: A human-readable text format, implemented via RapidJSON.
*   **Text**: A lightweight native text format supporting `Compact`, `Indented`, and box-drawing `Tree` layouts.
*   **S-Expressions (Sexp)**: A minimal Lisp-style parenthesised text format with zero external dependencies.
*   **XML**: A streaming XML 1.0 text format with standard entity escaping and `nil="true"` nullability.
*   **YAML**: A YAML 1.2 Core Schema text format supporting block and flow mappings/sequences.

Formats evaluated and documented as **not suitable** for the current streaming `Reader`/`Writer` concept (along with the architectural changes required to support them) include **TOML**, **BSON**, **FlatBuffers**, and **Protocol Buffers (Protobuf)** — see [Formats Not Suitable for the Current Framework](#formats-not-suitable-for-the-current-framework).

## Architecture

The framework is built on a layered architecture that decouples the object-level serialisation logic from the low-level format implementation.

### Customisation Point Objects (CPOs)

The primary entry points are the `serialise` and `deserialise` [Customisation Point Objects (CPOs)](https://quuxplusone.github.io/blog/2018/03/19/customization-points-for-functions/). These CPOs dispatch the work to the appropriate overload for the type being processed, supporting both intrusive (member functions) and non-intrusive (ADL-found free functions) patterns.

### Serialisers

User-level interaction typically happens through `WriteSerialiser` and `ReadSerialiser` templates. These act as wrappers around specific `Writer` or `Reader` implementations, providing a high-level API for serialising complex types and managing the serialisation state.

### Readers and Writers

At the lowest level, the framework defines concepts for **Readers** and **Writers**. These are responsible for the actual byte-level or text-level representation of fundamental primitive types.


.. doxygenconcept:: morpheus::serialisation::concepts::Reader
   :project: morpheus_core

.. doxygenconcept:: morpheus::serialisation::concepts::Writer
   :project: morpheus_core

.. doxygenconcept:: morpheus::serialisation::concepts::ReadSerialisable
   :project: morpheus_core

.. doxygenconcept:: morpheus::serialisation::concepts::WriteSerialisable
   :project: morpheus_core

## Supported Formats

### Binary

The binary format is designed for maximum performance and minimum storage overhead. It writes data as a raw byte stream. Note that the binary format requires many sequence types (like `std::vector`) to provide their size upfront during serialisation.

### JSON

The JSON format provides a human-readable representation of data. It is implemented using the RapidJSON library and supports all standard JSON data types.

### Text

The Text format (`TextWriter` / `TextReader`, aliased as `TextWriteSerialiser` / `TextReadSerialiser`) supports three layout modes via `TextFormat`:

*   **`TextFormat::Compact`**: Whitespace-delimited stream with length-prefixed strings and size-prefixed sequences for minimal overhead.
*   **`TextFormat::Indented`** (default): Streaming human-readable indented outline (`key: value` and `- item` lines).
*   **`TextFormat::Tree`**: Hierarchical box-drawing tree using UTF-8 connectors (`├─`, `└─`, `│`).

### Configurable Binary Encoding

All textual readers and writers (including `JsonWriter`/`JsonReader`, `TextWriter`/`TextReader`, `SexpWriter`/`SexpReader`, `XmlWriter`/`XmlReader`, `YamlWriter`/`YamlReader`, and future text formats) accept a `BinaryEncoding` parameter to control how raw byte blobs (`std::span<std::byte const>` / `std::vector<std::byte>`) are represented:

*   **`BinaryEncoding::Base64`** (default): RFC 4648 Base64 encoding.
*   **`BinaryEncoding::Hex`**: Uppercase hexadecimal encoding (two hex digits per byte, case-insensitive on read).

### S-Expressions (Sexp)

`SexpWriter` / `SexpReader` (`SexpWriteSerialiser` / `SexpReadSerialiser`) implement a native C++23 S-expression format with zero external dependencies:

*   **Library evaluation**: `BitPuffin/sexpresso` (referenced in [#176](https://github.com/Twon/Morpheus/issues/176)) is not packaged in Conan Center. Because S-expressions have a minimal canonical grammar (atoms, double-quoted escaped strings, parenthesised lists), a native implementation avoids third-party dependencies while supporting `nil` / `(some nil)` nested nullables, `NaN`/`Infinity`/`-Infinity`, configurable `BinaryEncoding`, and safe exception unwinding.
*   **Representation**: Composites are association lists `((key value) ...)`, sequences are lists `(e1 e2 ...)`, strings use double quotes with standard + `\xHH` escapes, and nullables use `nil` (or `(some nil)` for nested nullables).

### XML

`XmlWriter` / `XmlReader` (`XmlWriteSerialiser` / `XmlReadSerialiser`) implement a native C++23 single-pass streaming XML 1.0 format with zero external dependencies:

*   **Library evaluation**: `pugixml` (MIT, fast DOM), `tinyxml2` (zlib, DOM), and `expat` (MIT, read-only SAX) are available in Conan Center. `pugixml` is the strongest external option if full XPath 1.0 or DTD processing is ever required, whereas a native single-pass streaming implementation avoids full-document DOM allocation and extra Conan dependencies while cleanly supporting Clang-Tidy, IWYU, sanitizers, and Mull mutation testing.
*   **Representation**: Values are wrapped in `<root>...</root>`; composite fields use `<key>...</key>` for valid XML names or `<entry key="...">...</entry>` for arbitrary keys; sequence elements use `<item>...</item>`; nullables use `nil="true"` (with `some="N"` for nested nullables); special characters use standard XML entities (`&amp;`, `&lt;`, `&gt;`, `&quot;`, `&apos;`).
*   **Interoperability notes**: For lossless round-tripping of arbitrary C++ `std::string` payloads, `XmlWriter` escapes C0 control bytes (including NUL as `&#x00;`) and `0x7F` as `&#xHH;` references, and `XmlReader` decodes numeric references (`&#xHH;` / `&#DD;`) as single raw bytes in `0x00`–`0xFF` (rejecting code points above `0xFF`). Because strict XML 1.0 forbids NUL and most C0 control character references, payloads containing those bytes are intended for Morpheus-to-Morpheus round-tripping rather than strict third-party XML 1.0 parsers.

### YAML

`YamlWriter` / `YamlReader` (`YamlWriteSerialiser` / `YamlReadSerialiser`) implement a native C++23 YAML 1.2 Core Schema format supporting both block and flow mappings/sequences:

*   **Library evaluation**: `rapidyaml` (`ryml`, MIT, Conan Center — cited in [#102](https://github.com/Twon/Morpheus/issues/102)) is 10x–70x faster than `yaml-cpp` (MIT, Conan Center) and is the recommended third-party backend behind a PImpl boundary if full YAML 1.2 anchors, aliases, merge keys, or multiline block scalars (`|`/`>`) are ever required. The native Core Schema implementation covers all Morpheus `Reader`/`Writer` contracts with zero external dependencies.
*   **Representation**: Block/flow mappings (`key: value`, `{}`), sequences (`- item`, `[]`), `.nan`/`.inf`/`-.inf`, `null`/`~` (and local tag `!some:N null` for nested nullables), `#` comments, `---`/`...` document markers, and configurable `BinaryEncoding`.

### MessagePack (MsgPack)

`MsgPackWriter` / `MsgPackReader` (`MsgPackWriteSerialiser` / `MsgPackReadSerialiser`) implement a native C++23 streaming MessagePack format:

*   **Library evaluation**: `msgpack-cxx`, `msgpack-c`, and `mpack` are available in Conan Center (see [#344](https://github.com/Twon/Morpheus/issues/344)). Because the MessagePack specification is compact (~25 type tags, big-endian network byte order via `std::byteswap`), a native C++23 implementation avoids extra Conan dependencies, streams directly over `std::ostream`/`std::istream` for scalars and known-size sequences, buffers only composites and unknown-size sequences to emit exact pair/element counts, and uses bounded 64 KiB chunked reads matching `BinaryReader`.
*   **Representation**: Canonical compact MessagePack integer tiers (`fixint`, `uint8/16/32/64`, `int8/16/32/64`), IEEE 754 `float32`/`float64`, `str`, native `bin` for byte spans, `array`, `map`, `nil` (`0xC0`), and `fixext 1` (`0xD4`, ext type `0x01`) for nested nullables.

## Formats Not Suitable for the Current Framework

Several well-known serialisation formats were evaluated and found to conflict with Morpheus's current schema-less, forward-streaming `concepts::Reader` / `concepts::Writer` contract. Below is a summary of why each format is not a suitable drop-in fit and what architectural changes would be necessary to support it cleanly.

### TOML

*   **Evaluated libraries**: `tomlplusplus` (`toml++`, MIT, header-only, C++17–C++23, C++20 modules — recommended if ever adopted for config-only tables) and `toml11` (MIT, rich diagnostics).
*   **Why it does not fit**:
    1.  **Mandatory root table**: TOML 1.0 requires the top-level document to be a table (key-value map). Morpheus allows arbitrary root scalars, root sequences, and root nullables.
    2.  **No `null` type**: TOML deliberately omits `null` (relying on key omission). `beginNullable(bool)` must represent `null` in every value position, including inside sequences (`std::vector<std::optional<int>>`) and nested nullables.
    3.  **Signed 64-bit integer limit**: TOML 1.0 integers are strictly `int64_t`; `std::uint64_t` values above `INT64_MAX` cannot be represented losslessly.
*   **What would be necessary to support it**: Introduce a refined `DocumentWriter`/`DocumentReader` concept (or capability traits such as `requiresRootComposite()` and `supportsNulls()`) and key-omission optionality in `WriteSerialiser`/`ReadSerialiser` so absent composite keys map to `std::nullopt`.

### BSON

*   **Evaluated libraries**: `mongo-c-driver` in Conan Center bundles `libbson` alongside the full MongoDB client (no standalone `libbson` recipe); a native BSON 1.1 implementation would be preferable if MongoDB wire interoperability is ever required.
*   **Why it does not fit**:
    1.  **Mandatory root document**: Every BSON payload must be a top-level length-prefixed document, disallowing standalone root scalars, arrays, or `null` without synthetic wrapper keys.
    2.  **Missing `uint64_t` and `float32`**: BSON 1.1 only provides signed `int32`, signed `int64`, and `double` (`binary64`), preventing lossless `std::uint64_t > INT64_MAX` and distinct `float` roundtripping without non-standard Binary subtype encodings.
    3.  **Full-subtree byte-length buffering & string-keyed arrays**: Every document and array is prefixed by total byte length and arrays use decimal ASCII keys (`"0"`, `"1"`, ...), requiring full buffering with worse compactness than MessagePack.
*   **What would be necessary to support it**: A `DocumentWriter`/`DocumentReader` concept (composite-only roots) plus a documented numeric policy for `uint64_t` and `float`.

### FlatBuffers

*   **Evaluated libraries**: `flatbuffers` (Apache-2.0, Conan Center).
*   **Why it does not fit**:
    1.  **Schema-first IDL (`flatc`)**: Field names (`beginValue(std::string_view key)`) do not exist on the wire; layouts are fixed by compiled `.fbs` schemas and vtables.
    2.  **Back-to-front construction**: `FlatBufferBuilder` requires child strings, vectors, and sub-tables to be serialised *before* their parent table begins (passing `Offset<T>` handles), which is opposite to Morpheus's forward top-down `beginComposite()` -> `beginValue()` streaming model.
    3.  **Zero-copy in-place read model**: FlatBuffers' core advantage is reading fields in place from a contiguous `std::span<std::byte const>` without allocating owning C++ containers (`std::string`, `std::vector`). *(FlatBuffers' schema-less sibling, FlexBuffers, can fit a buffered writer, though MessagePack already provides compact schema-less binary.)*
*   **What would be necessary to support it**: A separate schema/zero-copy view layer (`SchemaSerialisable` trait or `flatc`-generated adapters operating directly over contiguous `std::span<std::byte const>` buffers).

### Protocol Buffers (Protobuf)

*   **Evaluated libraries**: `protobuf` (BSD-3-Clause, Conan Center; heavy transitive dependency graph including `abseil` and `protoc`).
*   **Why it does not fit**:
    1.  **Numeric field tags, not string keys**: Protobuf identifies fields by `(field_number << 3) | wire_type` varints rather than string names.
    2.  **Schema-required wire decoding**: Wire types are ambiguous without a `.proto` descriptor (e.g., wire type `2` encodes `string`, `bytes`, sub-messages, and packed repeated fields; wire type `0` encodes `int32`, `uint64`, zigzag `sint64`, `bool`, and enums).
    3.  **Root message & presence rules**: Only top-level messages are valid, nested messages must be byte-length prefixed, and proto3 omits default values unless explicit presence is declared in the schema.
*   **What would be necessary to support it**: Compile-time field-ID metadata (e.g. `Field<ID, "name">` traits or C++26 reflection / `boost::pfr` field-index mapping) and a schema-aware `TaggedWriter`/`TaggedReader` concept, or dedicated adapters for `protoc`-generated types.

## Benchmarking

Morpheus includes a Catch2 benchmark suite in `libraries/core/benchmarks/serialisation/` modelled on the `Monster` / `Weapon` / `Vec3` schema from [`fraillt/cpp_serializers_benchmark`](https://github.com/fraillt/cpp_serializers_benchmark) (see [#131](https://github.com/Twon/Morpheus/issues/131)). It measures serialisation latency, deserialisation latency, and payload size across `Binary`, `MsgPack`, `Json`, `Text` (`Compact`, `Indented`, `Tree`), `Sexp`, `Xml`, and `Yaml`.

## Usage Guide

### Serialising Data (Write)

To serialise an object, you create a `WriteSerialiser` with the desired `Writer` implementation and call the `serialise` function.

```cpp
#include "morpheus/core/serialisation/serialisers.hpp"
#include <iostream>
#include <vector>

void example() {
    // Compounding: Serialising a container of complex types
    std::vector<std::string> tags = {"engine", "graphics", "core"};
    morpheus::serialisation::JsonWriteSerialiser serialiser(std::cout);
    morpheus::serialisation::serialise(serialiser, tags);
}
```

### Deserialising Data (Read)

Deserialisation follows a similar pattern using `ReadSerialiser` and the `deserialise` function.

```cpp
#include "morpheus/core/serialisation/serialisers.hpp"
#include <sstream>
#include <vector>

void example() {
    std::stringstream ss(R"(["engine", "graphics", "core"])");
    morpheus::serialisation::JsonReadSerialiser serialiser(ss);
    auto tags = morpheus::serialisation::deserialise<std::vector<std::string>>(serialiser);
}
```

## Making Types Serialisable

### Intrusive Pattern

Add `serialise` and `deserialise` member functions to your class.

```cpp
struct MyStruct {
    int a;
    double b;

    template <typename Serialiser>
    void serialise(Serialiser& s) const {
        s.serialise("a", a);
        s.serialise("b", b);
    }

    template <typename Serialiser>
    void deserialise(Serialiser& s) {
        a = s.template deserialise<int>("a");
        b = s.template deserialise<double>("b");
    }
};
```

### Non-Intrusive Pattern (ADL)

Define free functions in the same namespace as your type.

```cpp
namespace my_namespace {
    struct MyOtherStruct {
        int x;
    };

    template <typename Serialiser>
    void serialise(Serialiser& s, MyOtherStruct const& val) {
        s.serialise("x", val.x);
    }

    template <typename Serialiser>
    void deserialise(Serialiser& s, MyOtherStruct& val) {
        val.x = s.template deserialise<int>("x");
    }
}
```

## Adapters: Deep Integration

One of the most powerful features of the Morpheus serialisation framework is its **Adapter** system. Adapters act as the "connective tissue" between the core framework and external libraries, allowing types from disparate sources to be serialised transparently.

The goal is to provide a "just-works" experience: once the relevant adapter header is included, types from that library can be used seamlessly within the serialisation pipeline.

### Standard Library (STL) Support

Morpheus provides out-of-the-box support for the majority of the C++ Standard Library. Adapters are located in `morpheus/core/serialisation/adapters/std/` and cover:

*   **Containers**: `std::vector`, `std::list`, `std::map`, `std::unordered_map`, `std::set`, etc. These leverage C++20 ranges for generic and efficient support.
*   **Vocabulary Types**: `std::optional`, `std::variant` (including `std::monostate`), `std::pair`, and `std::tuple`.
*   **Smart Pointers**: `std::unique_ptr` and `std::shared_ptr`.
*   **Time**: `std::chrono::duration` and `std::chrono::time_point`. In textual formats (JSON), these produce human-readable strings like `"100ms"`.
*   **Bytes**: `std::byte` is supported as a primitive. Arrays of bytes (such as `std::vector<std::byte>` or `std::span<std::byte const>`) are automatically encoded as **Base64 or hexidimal strings** in JSON to ensure compact and efficient storage of binary blobs.

### Formatting Adapters: Hex

Sometimes you want to explicitly control the textual representation of a value without changing its underlying type. The `Hex<T>` adapter allows you to serialise any integral type or `std::byte` as a hexadecimal string in textual formats.

```cpp
#include "morpheus/core/serialisation/adapters/hex.hpp"

void example() {
    std::byte secret{0xB4};
    morpheus::serialisation::JsonWriteSerialiser serialiser(std::cout);

    // Serialises as "0xB4" in JSON
    morpheus::serialisation::serialise(serialiser, morpheus::serialisation::Hex{secret});
}
```

In binary formats, `Hex<T>` is a zero-overhead pass-through that writes the raw bits, ensuring you don't pay a performance penalty for human-readable debugging elsewhere.

### External Library Integration (Boost)

The framework is designed to integrate with major C++ ecosystems to reduce boilerplate:

*   **Automatic Aggregate Serialisation**: Through `morpheus/core/serialisation/adapters/aggregate.hpp`, simple structs (aggregates) can opt-in to automatic serialisation via `boost::pfr`. This enables field-by-field serialisation without writing any manual logic.
*   **Stable Type Naming**: The `std::variant` adapter uses `boost::type_index` to ensure that type names stored in textual formats are stable and consistent regardless of the compiler or platform.

## Showcase: Compounding Types

The recursive nature of the framework allows for depth and complexity without additional effort. Below is a realistic example of a configuration structure compounding multiple STL types.

```cpp
#include "morpheus/core/serialisation/serialisers.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/adapters/std/map.hpp"
#include "morpheus/core/serialisation/adapters/std/variant.hpp"
#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/chrono.hpp"
#include <iostream>

struct AppConfig {
    std::string name;
    // Compounding: A map of dynamic properties using variants and containers
    std::map<std::string, std::variant<int, double, std::string, std::vector<int>>> properties;
    // An optional timeout duration
    std::optional<std::chrono::seconds> timeout;

    // Intrusive serialisation
    template <typename Serialiser>
    void serialise(Serialiser& s) const {
        s.serialise("name", name);
        s.serialise("properties", properties);
        s.serialise("timeout", timeout);
    }
};

void example() {
    AppConfig config{
        .name = "MorpheusEngine",
        .properties = {
            {"version", 1},
            {"threshold", 0.75},
            {"tags", std::vector{10, 20, 30}}
        },
        .timeout = std::chrono::seconds{30}
    };

    // Serialising the compound type to JSON
    morpheus::serialisation::JsonWriteSerialiser serialiser(std::cout);
    morpheus::serialisation::serialise(serialiser, config);
}
```
