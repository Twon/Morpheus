#pragma once

#include "morpheus/core/serialisation/concepts/reader.hpp"
#include "morpheus/core/serialisation/read_serialiser_decl.hpp"
#include "morpheus/core/serialisation/serialise.hpp"

#include <string_view>
#include <type_traits>

namespace morpheus::serialisation
{

template <concepts::Reader ReaderType>
template <typename T>
[[nodiscard]] auto ReadSerialiser<ReaderType>::deserialise() -> decltype(auto)
{
    return serialisation::deserialise.template operator()<ReadSerialiser<ReaderType>, T>(*this);
}

// template <concepts::Reader ReaderType>
// template <typename T, typename Allocator>
//[[nodiscard]] T ReadSerialiser<ReaderType>::deserialise(Allocator const& alloc)
//{
//     return mReader.template read<T>(alloc);
// }

template <concepts::Reader ReaderType>
template <typename T>
auto ReadSerialiser<ReaderType>::deserialise(T& value) -> void
{
    serialisation::deserialise(*this, value);
}

template <concepts::Reader ReaderType>
template <typename T>
[[nodiscard]] auto ReadSerialiser<ReaderType>::deserialise(std::string_view const key) -> decltype(auto)
{
    auto const scope = makeScopedValue(mReader, key);
    return serialisation::deserialise.template operator()<ReadSerialiser<ReaderType>, T>(*this);
}

template <concepts::Reader ReaderType>
template <typename T>
[[nodiscard]] auto ReadSerialiser<ReaderType>::sequence() -> concurrency::Generator<T>
{
    auto const size = mReader.beginSequence();
    auto g = mReader.template readElements<T>([this]() { return this->deserialise<T>(); }, size);

    for (auto&& item : g)
    {
        co_yield std::move(item);
    }

    mReader.endSequence();
}

template <concepts::Reader ReaderType>
template <typename T>
[[nodiscard]] auto ReadSerialiser<ReaderType>::sequence(std::string_view const key) -> concurrency::Generator<T>
{
    auto const scope = makeScopedValue(mReader, key);
    auto gen = sequence<T>();
    for (auto&& item : gen)
    {
        co_yield std::move(item);
    }
}

} // namespace morpheus::serialisation
