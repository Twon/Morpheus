#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/concepts/read_serialiser.hpp"
#include "morpheus/core/serialisation/json_reader.hpp"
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
void tryDeserialise(std::string const& input, bool const validate)
{
    try
    {
        std::istringstream iss(input);
        morpheus::serialisation::JsonReadSerialiser serialiser(std::in_place, iss, validate);
        [[maybe_unused]] auto const result = serialiser.template deserialise<T>();
    }
    catch (std::exception const&)
    {
        // Expected on malformed JSON or mismatched schema.
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(std::uint8_t const* data, std::size_t size)
{
    std::string const input(reinterpret_cast<char const*>(data), size);

    for (bool const validate : {true, false})
    {
        tryDeserialise<FuzzRecord>(input, validate);
        tryDeserialise<std::vector<std::byte>>(input, validate);
        tryDeserialise<std::vector<std::string>>(input, validate);
        tryDeserialise<std::int64_t>(input, validate);
        tryDeserialise<double>(input, validate);
    }

    return 0;
}
