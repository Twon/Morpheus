#pragma once

#include "morpheus/core/serialisation/concepts/read_serialisable.hpp"
#include "morpheus/core/serialisation/concepts/read_serialiser.hpp"
#include "morpheus/core/serialisation/concepts/write_serialisable.hpp"
#include "morpheus/core/serialisation/concepts/write_serialiser.hpp"
#include <boost/dynamic_bitset/dynamic_bitset.hpp>

#include <cstdint>
#include <stdexcept>
#include <type_traits>

namespace morpheus::serialisation::detail
{

template <concepts::WriteSerialiser Serialiser, typename Block, typename AllocatorOrContainer>
void serialise(Serialiser& serialiser, boost::dynamic_bitset<Block, AllocatorOrContainer> const& bits)
{
    static constexpr std::size_t bits_per_block = boost::dynamic_bitset<Block, AllocatorOrContainer>::bits_per_block;

    if (serialiser.writer().isTextual())
    {
        std::string str;
        boost::to_string(bits, str);
        serialiser.serialise(str);
    }
    else
    {
        std::size_t const numBlocks = (bits.size() + bits_per_block - 1) / bits_per_block;
        serialiser.writer().beginSequence(1 + numBlocks);
        serialiser.serialise(static_cast<std::uint64_t>(bits.size()));
        for (std::size_t i = 0; i < bits.size(); i += bits_per_block)
        {
            std::uint64_t block = 0;
            auto const maxBit = std::min<std::size_t>(bits_per_block, bits.size() - i);
            for (std::size_t j = 0; j < maxBit; ++j)
            {
                block |= bits[i + j] ? (std::uint64_t{1} << j) : std::uint64_t{0};
            }
            serialiser.serialise(block);
        }
        serialiser.writer().endSequence();
    }
}

template <concepts::ReadSerialiser Serialiser, typename Block, typename AllocatorOrContainer>
boost::dynamic_bitset<Block, AllocatorOrContainer> deserialise(Serialiser& serialiser, std::type_identity<boost::dynamic_bitset<Block, AllocatorOrContainer>>)
{
    static constexpr std::size_t bits_per_block = boost::dynamic_bitset<Block, AllocatorOrContainer>::bits_per_block;

    if (serialiser.reader().isTextual())
    {
        return boost::dynamic_bitset<Block, AllocatorOrContainer>{serialiser.template deserialise<std::string>()};
    }
    else
    {
        auto const numElements = serialiser.reader().beginSequence();
        auto const numBits = static_cast<std::size_t>(serialiser.template deserialise<std::uint64_t>());
        std::size_t const expectedBlocks = numBits == 0 ? 0 : 1 + (numBits - 1) / bits_per_block;
        if (numElements.has_value() && *numElements != 1 + expectedBlocks)
            throw std::runtime_error("Dynamic bitset bit count does not match sequence element count.");
        boost::dynamic_bitset<Block, AllocatorOrContainer> bits(numBits);
        for (std::size_t i = 0; i < bits.size(); i += bits_per_block)
        {
            auto const block = static_cast<Block>(serialiser.template deserialise<std::uint64_t>());
            auto const maxBit = std::min<std::size_t>(bits_per_block, bits.size() - i);
            for (std::size_t j = 0; j < maxBit; ++j)
            {
                bits[i + j] = (block & (Block(1) << j)) != 0;
            }
        }
        serialiser.reader().endSequence();
        return bits;
    }
}

} // namespace morpheus::serialisation::detail
