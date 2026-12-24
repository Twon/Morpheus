#pragma once

#include "morpheus/core/serialisation/concepts/reader_archetype.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace morpheus::serialisation
{

/// \class BinaryReader
///     A serialisation reader that reads from a binary stream but supports all underlying
///     input stream types which allows input from many sources including:
///         - Binary from block of memory.
///         - Binary from a file.
///         - Binary from memory mapped file.
///         - Binary from pipe.
/// \note This class does not support reading from a text based serialisation format.
class BinaryReader
{
public:
    BinaryReader(std::istream& inStream)
        : mInStream(inStream)
    {}

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::isTextual()
    static constexpr bool isTextual() noexcept { return false; }

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::beginComposite()
    void beginComposite() noexcept {}

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::endComposite()
    void endComposite() noexcept {}

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::beginValue(std::string_view const)
    void beginValue(std::string_view const) noexcept {}

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::endValue()
    void endValue() noexcept {}

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::beginSequence()
    std::optional<std::size_t> beginSequence() { return static_cast<std::size_t>(read<std::uint64_t>()); }

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::endSequence()
    void endSequence() noexcept {}

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::beginNullable()
    bool beginNullable() { return read<bool>(); }

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::endNullable()
    void endNullable() noexcept {}

    /// Reads a boolean from the serialisation.
    template <typename T>
    requires std::same_as<T, bool>
    T read()
    {
        auto const raw = read<std::uint8_t>();
        if (raw > 1)
            throwBinaryException("Invalid boolean value {} read from stream; expected 0 or 1.", raw);
        return raw != 0;
    }

    /// Reads an integral type, a float or double type, or std::byte from the serialisation.
    template <typename T>
    requires(std::integral<T> and not std::same_as<T, bool>) or std::floating_point<T> or std::same_as<T, std::byte>
    T read()
    {
        T value = {};
        auto const readSize = static_cast<std::size_t>(mInStream.rdbuf()->sgetn(reinterpret_cast<char*>(&value), sizeof(value)));
        if (readSize != sizeof(value))
            throwBinaryException("Error reading data from stream.  Attempted to read {} bytes, but only {} bytes were read.", sizeof(value), readSize);
        return value;
    }

    // clang-format off
    /// Reads a string type from the serialisation.
    template <typename T>
    requires std::is_same_v<T, std::string>
    T read()
    {
        constexpr std::size_t chunkSize = 65536;
        std::size_t const length = static_cast<std::size_t>(read<std::uint64_t>());
        T value;
        value.reserve(std::min(length, chunkSize));
        std::size_t totalRead = 0;
        while (totalRead < length)
        {
            auto const toRead = std::min(length - totalRead, chunkSize);
            auto const oldSize = value.size();
            value.resize(oldSize + toRead);
            auto const readSize = static_cast<std::size_t>(mInStream.rdbuf()->sgetn(value.data() + oldSize, static_cast<std::streamsize>(toRead)));
            totalRead += readSize;
            if (readSize != toRead)
                throwBinaryException("Error reading data from stream.  Attempted to read {} bytes, but only {} bytes were read.", length, totalRead);
        }
        return value;
    }

    /// Reads a stream of bytes into a vector from the serialisation.
    template <typename T>
    requires std::is_same_v<T, std::vector<std::byte>>
    T read()
    {
        constexpr std::size_t chunkSize = 65536;
        std::size_t const length = static_cast<std::size_t>(read<std::uint64_t>());
        T value;
        value.reserve(std::min(length, chunkSize));
        std::size_t totalRead = 0;
        while (totalRead < length)
        {
            auto const toRead = std::min(length - totalRead, chunkSize);
            auto const oldSize = value.size();
            value.resize(oldSize + toRead);
            auto const readSize = static_cast<std::size_t>(
                mInStream.rdbuf()->sgetn(reinterpret_cast<char*>(value.data() + oldSize), static_cast<std::streamsize>(toRead)));
            totalRead += readSize;
            if (readSize != toRead)
                throwBinaryException("Error reading data from stream.  Attempted to read {} bytes, but only {} bytes were read.", length, totalRead);
        }
        return value;
    }

    /// Read a sequence of elements from the serialisation.
    /// \tparam T The type of the elements to read.
    /// \tparam Fn The type of the function to read a single element.
    /// \param readOne The function to read a single element.
    /// \param size The number of elements to read, if known.
    /// \return A generator yielding the elements of the sequence.
    template <typename T, typename Fn>
    concurrency::Generator<T> readElements(Fn readOne, std::optional<std::size_t> size)
    {
        if (!size)
             throwBinaryException("Binary sequences must have a known size.");

        for (std::size_t i = 0; i < *size; ++i)
        {
            co_yield readOne();
        }
    }
    // clang-format on

private:
    std::istream& mInStream;
};

} // namespace morpheus::serialisation
