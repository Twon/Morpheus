#pragma once

#include "morpheus/core/base/export.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace morpheus::serialisation
{

/// \enum BinaryEncoding
///     Encoding format used to represent raw byte sequences in textual serialisation formats.
enum class BinaryEncoding : std::uint8_t
{
    Base64, ///< RFC 4648 Base64 encoding (default).
    Hex     ///< Uppercase hexadecimal encoding (two hex digits per byte).
};

/// Encode a span of bytes into a textual representation using the specified encoding.
/// \param[in] data The bytes to encode.
/// \param[in] encoding The encoding format to use.
/// \return The encoded string representation.
MORPHEUSCORE_EXPORT [[nodiscard]] std::string encodeBinary(std::span<std::byte const> data, BinaryEncoding encoding = BinaryEncoding::Base64);

/// Decode a textual representation back into a vector of bytes using the specified encoding.
/// \param[in] encoded The encoded string representation.
/// \param[in] encoding The encoding format used to encode the data.
/// \return The decoded byte sequence.
/// \throws std::invalid_argument If the encoded string is malformed for the specified encoding.
MORPHEUSCORE_EXPORT [[nodiscard]] std::vector<std::byte> decodeBinary(std::string_view encoded, BinaryEncoding encoding = BinaryEncoding::Base64);

} // namespace morpheus::serialisation
