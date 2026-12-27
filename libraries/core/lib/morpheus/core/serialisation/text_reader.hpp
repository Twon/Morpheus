#pragma once

#include "morpheus/core/base/export.hpp"
#include "morpheus/core/concurrency/generator.hpp"
#include "morpheus/core/serialisation/binary_encoding.hpp"
#include "morpheus/core/serialisation/concepts/reader_archetype.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"
#include "morpheus/core/serialisation/text_format.hpp"

#include <charconv>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <istream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <vector>

namespace morpheus::serialisation
{

/// \class TextReader
///     Implements the concept Reader for textual serialisation in Compact, Indented, or Tree layout modes.
class MORPHEUSCORE_EXPORT TextReader
{
public:
    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::canBeTextual()
    static constexpr bool canBeTextual() noexcept { return true; }

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::isTextual()
    static constexpr bool isTextual() noexcept { return true; }

    /// Construct a text reader from an input stream.
    /// \param[in] stream The input stream to read from. This must outlive the reader as it is held by reference.
    /// \param[in] format The text layout mode to parse.
    /// \param[in] binaryEncoding The textual encoding expected for raw byte sequences.
    explicit TextReader(std::istream& stream, TextFormat format = TextFormat::Indented, BinaryEncoding binaryEncoding = BinaryEncoding::Base64) noexcept;

    TextReader(TextReader const&) = delete;
    TextReader& operator=(TextReader const&) = delete;

    TextReader(TextReader&&) noexcept = default;
    TextReader& operator=(TextReader&&) noexcept = default;

    ~TextReader() = default;

    /// Query the configured text layout format.
    [[nodiscard]] TextFormat format() const noexcept { return mFormat; }

    /// Query the configured binary encoding for raw byte sequences.
    [[nodiscard]] BinaryEncoding binaryEncoding() const noexcept { return mBinaryEncoding; }

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::beginComposite()
    void beginComposite();

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::endComposite()
    void endComposite();

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::beginValue(std::string_view const)
    void beginValue(std::string_view key);

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::endValue()
    void endValue();

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::beginSequence()
    std::optional<std::size_t> beginSequence();

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::endSequence()
    void endSequence();

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::beginNullable()
    bool beginNullable();

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::endNullable()
    void endNullable();

    // clang-format off
    /// Read a boolean from the serialisation.
    template <typename T>
    requires std::same_as<T, bool>
    T read()
    {
        auto const token = readScalarToken();
        if (token == "true")
            return true;
        if (token == "false")
            return false;
        throwTextException("Unable to convert '{}' to boolean representation.", token);
    }

    /// Read a single byte from the serialisation.
    template <typename T>
    requires std::same_as<T, std::byte>
    T read()
    {
        return static_cast<std::byte>(read<std::uint8_t>());
    }

    /// Read an integral type from the serialisation.
    template <std::integral Integer>
    requires(not std::same_as<bool, Integer>)
    Integer read()
    {
        auto const token = readScalarToken();
        Integer value{};
        auto const* const begin = token.data();
        auto const* const end = token.data() + token.size();
        auto const result = std::from_chars(begin, end, value);
        if (result.ec != std::errc{} || result.ptr != end)
            throwTextException("Unable to convert '{}' to integral representation.", token);
        return value;
    }

    /// Read a floating point type from the serialisation.
    template <std::floating_point Float>
    Float read()
    {
        if constexpr (std::same_as<Float, float>)
            return readFloat();
        else
            return static_cast<Float>(readDouble());
    }

    /// Read a string from the serialisation.
    template <typename T>
    requires std::same_as<T, std::string>
    T read()
    {
        return readString();
    }

    /// Read a blob of binary data from the serialisation.
    template <typename T>
    requires std::same_as<T, std::vector<std::byte>>
    T read()
    {
        return readBytes();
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
        if (size)
        {
            for (std::size_t i = 0; i < *size; ++i)
                co_yield readOne();
        }
        else
        {
            while (!isAtEndSequence())
                co_yield readOne();
        }
    }
    // clang-format on

private:
    struct ParsedLine
    {
        std::size_t depth = 0;
        bool isBranch = false;
        std::string content;
    };

    struct Frame
    {
        enum class Kind : std::uint8_t
        {
            Composite,
            Sequence
        };

        Kind kind = Kind::Composite;
        std::size_t depth = 0;
        bool isEmpty = false;
    };

    [[nodiscard]] std::string readCompactToken();
    [[nodiscard]] std::string readCompactString();
    [[nodiscard]] std::string readScalarToken();
    [[nodiscard]] float readFloat();
    [[nodiscard]] double readDouble();
    [[nodiscard]] std::string readString();
    [[nodiscard]] std::vector<std::byte> readBytes();

    [[nodiscard]] std::optional<ParsedLine> const& peekLine();
    [[nodiscard]] std::optional<ParsedLine> takeLine();
    [[nodiscard]] ParsedLine parseLine(std::string_view rawLine) const;
    [[nodiscard]] std::size_t expectedDepth() const noexcept;
    void ensureItemPrepared();
    [[nodiscard]] bool isAtEndSequence();

    std::reference_wrapper<std::istream> mStream;
    TextFormat mFormat = TextFormat::Indented;
    BinaryEncoding mBinaryEncoding = BinaryEncoding::Base64;

    // Indented / Tree mode state
    std::optional<ParsedLine> mBufferedLine;
    bool mEofReached = false;
    std::vector<Frame> mFrames;
    std::optional<std::optional<std::string>> mPreparedValue;
};

} // namespace morpheus::serialisation
