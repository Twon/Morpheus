#pragma once

#include "morpheus/core/base/export.hpp"
#include "morpheus/core/serialisation/concepts/writer_archetype.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ostream>
#include <span>
#include <string_view>
#include <type_traits>
#include <vector>

namespace morpheus::serialisation
{

/// \class MsgPackWriter
///     Implements the concept Writer for streaming MessagePack binary serialisation.
///     Produces canonical big-endian MessagePack frames directly to the output stream,
///     buffering only composites (and unknown-size sequences) so exact map/array counts
///     are emitted in the MessagePack header.
class MORPHEUSCORE_EXPORT MsgPackWriter
{
public:
    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::isTextual()
    static constexpr bool isTextual() noexcept { return false; }

    /// Construct a MessagePack writer from an output stream.
    /// \param[in] stream The output stream to write to. This must outlive the writer as it is held by reference.
    explicit MsgPackWriter(std::ostream& stream) noexcept;

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::beginComposite()
    void beginComposite();

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::endComposite()
    void endComposite();

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::beginValue(std::string_view const)
    void beginValue(std::string_view key);

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::endValue()
    void endValue() noexcept;

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::beginSequence(std::optional<std::size_t>)
    void beginSequence(std::optional<std::size_t> size = std::nullopt);

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::endSequence()
    void endSequence();

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::beginNullable(bool const)
    void beginNullable(bool null);

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::endNullable()
    void endNullable() noexcept;

    /// Write a boolean to the serialisation.
    void write(bool value);
    /// Write a single byte to the serialisation.
    void write(std::byte value);
    /// Write an 8-bit unsigned integer to the serialisation.
    void write(std::uint8_t value);
    /// Write an 8-bit signed integer to the serialisation.
    void write(std::int8_t value);
    /// Write a 16-bit unsigned integer to the serialisation.
    void write(std::uint16_t value);
    /// Write a 16-bit signed integer to the serialisation.
    void write(std::int16_t value);
    /// Write a 32-bit unsigned integer to the serialisation.
    void write(std::uint32_t value);
    /// Write a 32-bit signed integer to the serialisation.
    void write(std::int32_t value);
    /// Write a 64-bit unsigned integer to the serialisation.
    void write(std::uint64_t value);
    /// Write a 64-bit signed integer to the serialisation.
    void write(std::int64_t value);

    // clang-format off
    /// Write any other integral type (e.g., platform integer aliases or character integer types) to the serialisation.
    template <std::integral Integer>
    requires(not std::same_as<Integer, bool> && not std::same_as<Integer, std::uint8_t> && not std::same_as<Integer, std::int8_t> &&
             not std::same_as<Integer, std::uint16_t> && not std::same_as<Integer, std::int16_t> &&
             not std::same_as<Integer, std::uint32_t> && not std::same_as<Integer, std::int32_t> &&
             not std::same_as<Integer, std::uint64_t> && not std::same_as<Integer, std::int64_t>)
    void write(Integer const value)
    {
        if constexpr (std::is_signed_v<Integer>)
            write(static_cast<std::int64_t>(value));
        else
            write(static_cast<std::uint64_t>(value));
    }
    // clang-format on

    /// Write a single precision floating point value to the serialisation.
    void write(float value);
    /// Write a double precision floating point value to the serialisation.
    void write(double value);

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::write(std::string_view const)
    void write(std::string_view value);
    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::write(std::span<std::byte const> const)
    void write(std::span<std::byte const> value);

    // clang-format off
    /// Write a null-terminated C-string to the serialisation.
    template <typename T>
    requires(std::same_as<std::remove_cvref_t<T>, char const*> || std::same_as<std::remove_cvref_t<T>, char*>)
    void write(T const str)
    {
        write(str != nullptr ? std::string_view(str) : std::string_view{});
    }
    // clang-format on

    /// Write a string literal to the serialisation.
    template <std::size_t N>
    void write(char const (&str)[N])
    {
        write(std::string_view(str, N - 1));
    }

    /// Write a mutable character buffer bounded at the first NUL or N bytes.
    template <std::size_t N>
    void write(char (&str)[N])
    {
        auto const* const nul = std::char_traits<char>::find(str, N, '\0');
        std::size_t const len = nul != nullptr ? static_cast<std::size_t>(nul - str) : N;
        write(std::string_view(str, len));
    }

private:
    struct Frame
    {
        enum class Kind : std::uint8_t
        {
            Composite,
            Sequence
        };

        Kind kind = Kind::Composite;
        bool buffered = false;
        std::size_t count = 0;
        std::vector<std::byte> buffer;
    };

    void emitByte(std::uint8_t byte);
    void emitBytes(std::span<std::byte const> bytes);
    void writeBigEndian16(std::uint16_t value);
    void writeBigEndian32(std::uint32_t value);
    void writeBigEndian64(std::uint64_t value);
    void writeHeader32(std::uint8_t tag32, std::size_t size, std::string_view kind);
    void writeUnsigned(std::uint64_t value);
    void writeUnsignedMultiByte(std::uint64_t value);
    void writeSigned(std::int64_t value);
    void writeStringPayload(std::string_view value);
    void writeArrayHeader(std::size_t size);
    void writeMapHeader(std::size_t count);
    void recordElementComplete() noexcept;

    std::ostream& mStream;
    std::vector<Frame> mFrames;
    std::size_t mConsecutiveNonNullables = 0;
    int mInitialUncaughtExceptions = 0;
};

} // namespace morpheus::serialisation
