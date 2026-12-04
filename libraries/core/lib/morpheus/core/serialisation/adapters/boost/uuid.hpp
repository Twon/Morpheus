#pragma once

// IWYU pragma: always_keep
#include "morpheus/core/conformance/ranges.hpp"
#include "morpheus/core/serialisation/concepts/read_serialiser.hpp"
#include "morpheus/core/serialisation/concepts/write_serialiser.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"

#include <boost/uuid/string_generator.hpp>
#include <boost/uuid/uuid.hpp>
#include <boost/uuid/uuid_io.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

namespace morpheus::serialisation::detail
{

template <concepts::WriteSerialiser Serialiser>
void serialise(Serialiser& serialiser, boost::uuids::uuid const& value)
{
    if (serialiser.writer().isTextual())
    {
        serialiser.serialise(boost::uuids::to_string(value));
    }
    else
    {
        serialiser.writer().write(std::as_bytes(std::span{value.begin(), value.size()}));
    }
}

template <concepts::ReadSerialiser Serialiser>
boost::uuids::uuid deserialise(Serialiser& serialiser, std::type_identity<boost::uuids::uuid>)
{
    if (serialiser.reader().isTextual())
    {
        return boost::uuids::string_generator{}(serialiser.template deserialise<std::string>());
    }

    auto const bytes = serialiser.reader().template read<std::vector<std::byte>>();
    if (bytes.size() != boost::uuids::uuid::static_size()) [[unlikely]]
    {
        throwBinaryException("Invalid UUID binary size: expected {} bytes, got {} bytes.", boost::uuids::uuid::static_size(), bytes.size());
    }

    boost::uuids::uuid uuid{};
    conf::ranges::transform(bytes, uuid.begin(), [](std::byte const byte) { return std::to_integer<std::uint8_t>(byte); });
    return uuid;
}

} // namespace morpheus::serialisation::detail
