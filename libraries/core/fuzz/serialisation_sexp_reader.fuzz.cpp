#include "morpheus/core/serialisation/adapters/std/optional.hpp"
#include "morpheus/core/serialisation/adapters/std/vector.hpp"
#include "morpheus/core/serialisation/binary_encoding.hpp"
#include "morpheus/core/serialisation/concepts/read_serialiser.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"
#include "morpheus/core/serialisation/sexp_reader.hpp"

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
void tryDeserialise(std::string const& input, morpheus::serialisation::BinaryEncoding const encoding)
{
    try
    {
        std::istringstream iss(input);
        morpheus::serialisation::SexpReadSerialiser serialiser(std::in_place, iss, encoding);
        [[maybe_unused]] auto const result = serialiser.template deserialise<T>();
    }
    catch (std::exception const&)
    {
        // Expected on malformed S-expressions or mismatched schema.
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(std::uint8_t const* data, std::size_t size)
{
    std::string const input(reinterpret_cast<char const*>(data), size);

    for (auto const encoding : {morpheus::serialisation::BinaryEncoding::Base64, morpheus::serialisation::BinaryEncoding::Hex})
    {
        tryDeserialise<FuzzRecord>(input, encoding);
        tryDeserialise<std::vector<std::byte>>(input, encoding);
        tryDeserialise<std::vector<std::string>>(input, encoding);
        tryDeserialise<std::optional<std::optional<std::int32_t>>>(input, encoding);
        tryDeserialise<std::int64_t>(input, encoding);
        tryDeserialise<double>(input, encoding);
    }

    return 0;
}
