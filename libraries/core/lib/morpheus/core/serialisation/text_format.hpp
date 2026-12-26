#pragma once

#include <cstdint>

namespace morpheus::serialisation
{

/// \enum TextFormat
///     Output and input layout mode for TextWriter and TextReader.
enum class TextFormat : std::uint8_t
{
    Compact,  ///< Compact whitespace-delimited stream (Boost.Serialization-style, length-prefixed strings, size-prefixed sequences).
    Indented, ///< Streaming human-readable indented outline tree (key: value and - item lines).
    Tree      ///< Hierarchical box-drawing tree (Unix tree-style using UTF-8 branch connectors).
};

} // namespace morpheus::serialisation
