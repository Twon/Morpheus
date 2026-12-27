#pragma once

#include "morpheus/core/base/export.hpp"
#include "morpheus/core/concurrency/generator.hpp"
#include "morpheus/core/serialisation/binary_encoding.hpp"
#include "morpheus/core/serialisation/concepts/reader_archetype.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"

#include <charconv>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <istream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <vector>

namespace morpheus::serialisation
{

/// \class SexpReader
///     Implements the concept Reader for S-expression textual serialisation.
class MORPHEUSCORE_EXPORT SexpReader
{
public:
    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::canBeTextual()
    static constexpr bool canBeTextual() noexcept { return true; }

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::isTextual()
    static constexpr bool isTextual() noexcept { return true; }

    /// Construct an S-expression reader from an input stream.
    /// \param[in] stream The input stream to read from. This must outlive the reader as it is held by reference.
    /// \param[in] binaryEncoding The textual encoding expected for raw byte sequences.
    explicit SexpReader(std::istream& stream, BinaryEncoding binaryEncoding = BinaryEncoding::Base64) noexcept;

    SexpReader(SexpReader const&) = delete;
    SexpReader& operator=(SexpReader const&) = delete;

    SexpReader(SexpReader&&) noexcept;
    SexpReader& operator=(SexpReader&&) noexcept;

    ~SexpReader();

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
        auto const token = readAtomToken();
        if (token == "true")
            return true;
        if (token == "false")
            return false;
        throwSexpException("Unable to convert '{}' to boolean representation.", token);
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
        auto const token = readAtomToken();
        auto const* const begin = token.data();
        auto const* const end = token.data() + token.size();
        if constexpr (std::same_as<Integer, char8_t> || std::same_as<Integer, char16_t> || std::same_as<Integer, char32_t> ||
                      std::same_as<Integer, wchar_t>)
        {
            using Wide = std::conditional_t<std::is_signed_v<Integer>, std::int64_t, std::uint64_t>;
            Wide parsed{};
            auto const result = std::from_chars(begin, end, parsed);
            if (result.ec != std::errc{} || result.ptr != end || parsed < static_cast<Wide>(std::numeric_limits<Integer>::min()) ||
                parsed > static_cast<Wide>(std::numeric_limits<Integer>::max()))
                throwSexpException("Unable to convert '{}' to integral representation.", token);
            return static_cast<Integer>(parsed);
        }
        else
        {
            Integer value{};
            auto const result = std::from_chars(begin, end, value);
            if (result.ec != std::errc{} || result.ptr != end)
                throwSexpException("Unable to convert '{}' to integral representation.", token);
            return value;
        }
    }

    /// Read a floating point type from the serialisation.
    template <std::floating_point Float>
    Float read()
    {
        if constexpr (std::same_as<Float, float>)
            return readFloat();
        else if constexpr (std::same_as<Float, double>)
            return readDouble();
        else
            return readLongDouble();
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
    struct Node;

    struct Frame
    {
        enum class Kind : std::uint8_t
        {
            Composite,
            Sequence
        };

        Kind kind = Kind::Composite;
        Node const* node = nullptr;
        std::size_t index = 0;
    };

    [[nodiscard]] int peekChar();
    [[nodiscard]] int getChar();
    void skipWhitespace();
    [[nodiscard]] std::string parseAtom();
    [[nodiscard]] std::string parseQuotedString();
    [[nodiscard]] Node parseNode(std::size_t depth = 0);

    [[nodiscard]] Node const& acquireCurrentNode();
    [[nodiscard]] Node const& consumeCurrentNode();

    [[nodiscard]] std::string readAtomToken();
    [[nodiscard]] float readFloat();
    [[nodiscard]] double readDouble();
    [[nodiscard]] long double readLongDouble();
    [[nodiscard]] std::string readString();
    [[nodiscard]] std::vector<std::byte> readBytes();
    [[nodiscard]] bool isAtEndSequence() const noexcept;

    std::reference_wrapper<std::istream> mStream;
    BinaryEncoding mBinaryEncoding = BinaryEncoding::Base64;
    std::unique_ptr<Node> mRoot;
    Node const* mCurrent = nullptr;
    std::vector<Frame> mFrames;
};

} // namespace morpheus::serialisation
