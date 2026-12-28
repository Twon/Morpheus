#include "morpheus/core/serialisation/adapters/boost/dynamic_bitset.hpp"
#include "morpheus/core/serialisation/adapters/std/array.hpp"
#include "morpheus/core/serialisation/adapters/std/bitset.hpp"
#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/tuple.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/concepts/read_serialiser.hpp"
#include "morpheus/core/serialisation/msgpack_reader.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"

#include <boost/dynamic_bitset/dynamic_bitset.hpp>

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace
{

struct FuzzRecord
{
    bool flag = false;
    std::int64_t count = 0;
    double ratio = 0.0;
    std::string label;
    std::optional<std::int32_t> optionalId;
    std::vector<std::int32_t> values;

    template <morpheus::serialisation::concepts::ReadSerialiser Serialiser>
    void deserialise(Serialiser& s)
    {
        flag = s.template deserialise<bool>("flag");
        count = s.template deserialise<std::int64_t>("count");
        ratio = s.template deserialise<double>("ratio");
        label = s.template deserialise<std::string>("label");
        optionalId = s.template deserialise<std::optional<std::int32_t>>("optionalId");
        values = s.template deserialise<std::vector<std::int32_t>>("values");
    }
};

template <typename T>
void tryDeserialise(std::string const& input)
{
    try
    {
        std::istringstream iss(input, std::ios::binary);
        morpheus::serialisation::MsgPackReadSerialiser serialiser(std::in_place, iss);
        [[maybe_unused]] auto const result = serialiser.template deserialise<T>();
    }
    catch (std::exception const&)
    {
        // Expected on malformed MessagePack or mismatched schema.
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(std::uint8_t const* data, std::size_t size)
{
    std::string const input(reinterpret_cast<char const*>(data), size);

    tryDeserialise<FuzzRecord>(input);
    tryDeserialise<std::vector<std::byte>>(input);
    tryDeserialise<std::vector<std::string>>(input);
    tryDeserialise<std::optional<std::optional<std::int32_t>>>(input);
    tryDeserialise<std::tuple<std::array<std::int32_t, 2>, std::int32_t>>(input);
    tryDeserialise<std::bitset<128>>(input);
    tryDeserialise<boost::dynamic_bitset<std::uint64_t>>(input);
    tryDeserialise<std::int64_t>(input);
    tryDeserialise<float>(input);
    tryDeserialise<double>(input);

    return 0;
}
