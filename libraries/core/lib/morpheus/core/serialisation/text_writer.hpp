#pragma once

#include "morpheus/core/base/export.hpp"
#include "morpheus/core/serialisation/binary_encoding.hpp"
#include "morpheus/core/serialisation/concepts/writer_archetype.hpp"
#include "morpheus/core/serialisation/text_format.hpp"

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

/// \class TextWriter
///     Implements the concept Writer for textual serialisation in Compact, Indented, or Tree layout modes.
class MORPHEUSCORE_EXPORT TextWriter
{
public:
    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::canBeTextual()
    static constexpr bool canBeTextual() noexcept { return true; }

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::isTextual()
    static constexpr bool isTextual() noexcept { return true; }

    /// Construct a text writer from an output stream.
    /// \param[in] stream The output stream to write to. This must outlive the writer as it is held by reference.
    /// \param[in] format The text layout mode to emit.
    /// \param[in] binaryEncoding The textual encoding to use for raw byte sequences.
    explicit TextWriter(std::ostream& stream, TextFormat format = TextFormat::Indented, BinaryEncoding binaryEncoding = BinaryEncoding::Base64) noexcept;

    /// Query the configured text layout format.
    [[nodiscard]] TextFormat format() const noexcept { return mFormat; }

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
    /// Write a single precision floating point value to the serialisation.
    void write(float value);
    /// Write a double precision floating point value to the serialisation.
    void write(double value);

    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::write(std::string_view const)
    void write(std::string_view value);
    /// \copydoc morpheus::serialisation::concepts::WriterArchetype::write(std::span<std::byte const> const)
    void write(std::span<std::byte const> value);

    /// Write a null-terminated C-string pointer to the serialisation.
    /// Constrained to pointer arguments so string literals still select the length-preserving array overload.
    template <typename T>
    requires std::same_as<std::remove_cvref_t<T>, char const*> || std::same_as<std::remove_cvref_t<T>, char*>
    void write(T str)
    {
        write(str != nullptr ? std::string_view(str) : std::string_view{});
    }

    /// Write a string literal to the serialisation.
    template <std::size_t N>
    void write(char const (&str)[N])
    {
        write(std::string_view(str, N - 1));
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
        bool hasChildren = false;
    };

    struct TreeNode
    {
        enum class Kind : std::uint8_t
        {
            Scalar,
            Composite,
            Sequence
        };

        Kind kind = Kind::Scalar;
        std::string key;
        std::string value;
        std::vector<TreeNode> children;
    };

    void writeRaw(std::string_view text);
    void writeRawChar(char c);
    void writeIndent(std::size_t depth);
    void writeCompactToken(std::string_view token);
    void writeScalarToken(std::string_view token);
    void prepareIndentedSequenceItem();
    void attachTreeNode(TreeNode node);
    void renderTreeNode(TreeNode const& node);
    void renderTreeChildren(std::vector<TreeNode> const& children, bool isComposite, std::string const& prefix, bool leadingNewline);

    std::ostream& mStream;
    TextFormat mFormat = TextFormat::Indented;
    BinaryEncoding mBinaryEncoding = BinaryEncoding::Base64;

    // Compact mode state
    bool mCompactHasWritten = false;

    // Indented mode state
    std::vector<Frame> mFrames;
    bool mExpectingInlinePrefix = false;

    // Tree mode state
    std::vector<TreeNode> mTreeStack;
    std::vector<std::string> mPendingKeys;

    // Nested nullable tracking for Indented / Tree modes
    std::size_t mConsecutiveNonNullables = 0;
};

} // namespace morpheus::serialisation
