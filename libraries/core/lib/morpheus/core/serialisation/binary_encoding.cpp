#include "morpheus/core/serialisation/binary_encoding.hpp"

#include "morpheus/core/conformance/format.hpp"

#include <boost/archive/iterators/base64_from_binary.hpp>
#include <boost/archive/iterators/binary_from_base64.hpp>
#include <boost/archive/iterators/transform_width.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace morpheus::serialisation
{

namespace
{

constexpr std::array<char, 16> hexDigits = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'};

[[nodiscard]] constexpr int hexNibble(char const c) noexcept
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return (c - 'A') + 10;
    if (c >= 'a' && c <= 'f')
        return (c - 'a') + 10;
    return -1;
}

[[nodiscard]] std::string encodeBase64(std::span<std::byte const> const data)
{
    if (data.empty())
        return {};

    using namespace boost::archive::iterators;
    using Base64Enc = base64_from_binary<transform_width<unsigned char const*, 6, 8>>;

    auto const* const raw = reinterpret_cast<unsigned char const*>(data.data());
    std::string encoded(Base64Enc(raw), Base64Enc(raw + data.size()));

    // Add RFC-compliant Base64 padding if the input size is not a multiple of 3.
    encoded.append((3 - data.size() % 3) % 3, '=');
    return encoded;
}

[[nodiscard]] std::vector<std::byte> decodeBase64(std::string_view const encoded)
{
    if (encoded.empty())
        return {};

    std::string stripped;
    stripped.reserve(encoded.size());
    std::size_t paddingCount = 0;
    bool seenPadding = false;
    for (char const c : encoded)
    {
        if (c == '=')
        {
            seenPadding = true;
            ++paddingCount;
            continue;
        }
        if (seenPadding)
            throw std::invalid_argument("Invalid Base64 string: non-padding character after '='");
        stripped.push_back(c);
    }

    if (stripped.empty() || paddingCount > 2 || (stripped.size() % 4 == 1) || (paddingCount > 0 && ((stripped.size() + paddingCount) % 4 != 0)))
        throw std::invalid_argument("Invalid Base64 string length or padding");

    using namespace boost::archive::iterators;
    using Base64Dec = transform_width<binary_from_base64<std::string::const_iterator>, 8, 6>;

    // Omit capacity reserve arithmetic (e.g. (size * 3) / 4): arithmetic inside reserve() only affects
    // capacity hints and produces equivalent surviving mutants under Mull.
    std::vector<std::byte> decoded;
    try
    {
        std::transform(
            Base64Dec(stripped.begin()), Base64Dec(stripped.end()), std::back_inserter(decoded), [](auto const c) { return static_cast<std::byte>(c); });
    }
    catch (std::exception const& e)
    {
        throw std::invalid_argument(conf::fmt::format("Failed to decode Base64 string: {}", e.what()));
    }
    return decoded;
}

[[nodiscard]] std::string encodeHex(std::span<std::byte const> const data)
{
    // Pre-size rather than reserve() + push_back() so size arithmetic is observable and kills Mull mutants.
    std::string encoded(data.size() * 2, '\0');
    for (std::size_t i = 0; i < data.size(); ++i)
    {
        auto const value = static_cast<std::uint8_t>(data[i]);
        encoded[i * 2] = hexDigits[(value >> 4U) & 0x0FU];
        encoded[(i * 2) + 1] = hexDigits[value & 0x0FU];
    }
    return encoded;
}

[[nodiscard]] std::vector<std::byte> decodeHex(std::string_view const encoded)
{
    if ((encoded.size() % 2) != 0)
        throw std::invalid_argument("Invalid hex string: odd number of characters");

    // Pre-size rather than reserve() + push_back() so size arithmetic is observable and kills Mull mutants.
    std::vector<std::byte> decoded(encoded.size() / 2);
    for (std::size_t i = 0; i < encoded.size(); i += 2)
    {
        int const high = hexNibble(encoded[i]);
        int const low = hexNibble(encoded[i + 1]);
        if (high < 0 || low < 0)
            throw std::invalid_argument("Invalid hex string: non-hexadecimal character encountered");
        decoded[i / 2] = static_cast<std::byte>((static_cast<unsigned>(high) << 4U) | static_cast<unsigned>(low));
    }
    return decoded;
}

} // namespace

std::string encodeBinary(std::span<std::byte const> const data, BinaryEncoding const encoding)
{
    switch (encoding)
    {
    case BinaryEncoding::Base64:
        return encodeBase64(data);
    case BinaryEncoding::Hex:
        return encodeHex(data);
    }
    throw std::invalid_argument("Unsupported binary encoding");
}

std::vector<std::byte> decodeBinary(std::string_view const encoded, BinaryEncoding const encoding)
{
    switch (encoding)
    {
    case BinaryEncoding::Base64:
        return decodeBase64(encoded);
    case BinaryEncoding::Hex:
        return decodeHex(encoded);
    }
    throw std::invalid_argument("Unsupported binary encoding");
}

} // namespace morpheus::serialisation
