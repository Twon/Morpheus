#pragma once

#include "morpheus/core/base/export.hpp"
#include "morpheus/core/serialisation/binary_encoding.hpp"
#include "morpheus/core/serialisation/concepts/writer_archetype.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace morpheus::serialisation
{

/// \class XmlWriter
///     Implements the concept Writer for streaming XML 1.0 serialisation.
class MORPHEUSCORE_EXPORT XmlWriter
{
public:
    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::canBeTextual()
    static constexpr bool canBeTextual() noexcept { return true; }

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::isTextual()
    static constexpr bool isTextual() noexcept { return true; }

    /// Construct an XML writer from an output stream.
    /// \param[in] stream The output stream to write to. This must outlive the writer as it is held by reference.
    /// \param[in] binaryEncoding The textual encoding to use for raw byte sequences.
    explicit XmlWriter(std::ostream& stream, BinaryEncoding binaryEncoding = BinaryEncoding::Base64) noexcept;

    /// Query the configured binary encoding for raw byte sequences.
    [[nodiscard]] BinaryEncoding binaryEncoding() const noexcept { return mBinaryEncoding; }

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::beginComposite()
    void beginComposite();

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::endComposite()
    void endComposite();

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::beginValue(std::string_view const)
    void beginValue(std::string_view key);

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::endValue()
    void endValue();

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::beginSequence(std::optional<std::size_t>)
    void beginSequence(std::optional<std::size_t> size = std::nullopt);

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::endSequence()
    void endSequence();

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::beginNullable(bool const)
    void beginNullable(bool null);

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::endNullable()
    void endNullable();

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
    /// Write an extended precision floating point value to the serialisation.
    void write(long double value);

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
        std::string tag;
    };

    struct ElementHeader
    {
        std::string tag;
        std::optional<std::string> keyAttr;
    };

    void writeRaw(std::string_view text);
    void writeRawChar(char c);
    [[nodiscard]] ElementHeader resolveNextElement();
    void writeOpenTagStart(ElementHeader const& header);
    void writeScalar(std::string_view content);

    std::ostream& mStream;
    BinaryEncoding mBinaryEncoding = BinaryEncoding::Base64;
    std::vector<Frame> mFrames;
    std::optional<std::string> mPendingKey;
    std::size_t mNonNullDepth = 0;
    int mInitialUncaughtExceptions = 0;
};

} // namespace morpheus::serialisation
