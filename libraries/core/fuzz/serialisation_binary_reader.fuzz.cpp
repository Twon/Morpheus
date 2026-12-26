#include "morpheus/core/serialisation/adapters/aggregate.hpp"
#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/binary_reader.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace
{

template <typename T>
void tryDeserialise(std::string const& input)
{
    try
    {
        std::istringstream iss(input);
        morpheus::serialisation::BinaryReadSerialiser serialiser(std::in_place, iss);
        [[maybe_unused]] auto const result = serialiser.template deserialise<T>();
    }
    catch (std::exception const&)
    {
        // Expected on truncated or malformed binary streams.
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(std::uint8_t const* data, std::size_t size)
{
    std::string const input(reinterpret_cast<char const*>(data), size);

    tryDeserialise<std::int64_t>(input);
    tryDeserialise<double>(input);
    tryDeserialise<bool>(input);
    tryDeserialise<std::byte>(input);
    tryDeserialise<std::optional<std::int32_t>>(input);
    tryDeserialise<std::string>(input);
    tryDeserialise<std::vector<std::byte>>(input);

    return 0;
}
