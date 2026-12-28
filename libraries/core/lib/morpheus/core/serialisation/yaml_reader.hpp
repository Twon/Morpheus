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
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace morpheus::serialisation
{

namespace detail
{
struct YamlNode;
} // namespace detail

/// \class YamlReader
///     Implements the concept Reader for YAML 1.2 Core Schema textual serialisation.
class MORPHEUSCORE_EXPORT YamlReader
{
public:
    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::canBeTextual()
    static constexpr bool canBeTextual() noexcept { return true; }

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::isTextual()
    static constexpr bool isTextual() noexcept { return true; }

    /// Construct a YAML reader from an input stream.
    /// \param[in] stream The input stream to read from. This must outlive the reader as it is held by reference.
    /// \param[in] binaryEncoding The textual encoding expected for raw byte sequences.
    explicit YamlReader(std::istream& stream, BinaryEncoding binaryEncoding = BinaryEncoding::Base64) noexcept;

    YamlReader(YamlReader const&) = delete;
    YamlReader& operator=(YamlReader const&) = delete;

    YamlReader(YamlReader&&) noexcept;
    YamlReader& operator=(YamlReader&&) noexcept;

    ~YamlReader();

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
        return readBool();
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
        auto const token = readPlainScalarToken("integral");
        std::string_view view = token;
        int base = 10;
        if (view.starts_with("0x"))
        {
            base = 16;
            view.remove_prefix(2);
            if (view.starts_with('-'))
                throwYamlException("Unable to convert '{}' to integral representation.", token);
        }
        else if (view.starts_with("0o"))
        {
            base = 8;
            view.remove_prefix(2);
            if (view.starts_with('-'))
                throwYamlException("Unable to convert '{}' to integral representation.", token);
        }
        else if (view.starts_with('+') && !view.starts_with("+-"))
        {
            view.remove_prefix(1);
        }

        Integer value{};
        auto const* const begin = view.data();
        auto const* const end = view.data() + view.size();
        auto const result = std::from_chars(begin, end, value, base);
        if (result.ec != std::errc{} || result.ptr != end)
            throwYamlException("Unable to convert '{}' to integral representation.", token);
        return value;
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
            return static_cast<Float>(readLongDouble());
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
    struct Frame
    {
        enum class Kind : std::uint8_t
        {
            Composite,
            Sequence
        };

        Kind kind = Kind::Composite;
        detail::YamlNode const* node = nullptr;
        std::size_t index = 0;
    };

    void ensureParsed();
    [[nodiscard]] detail::YamlNode const* peekCurrentNode();
    [[nodiscard]] detail::YamlNode const* consumeCurrentNode();
    [[nodiscard]] bool isAtEndSequence() const noexcept;

    [[nodiscard]] std::string readPlainScalarToken(std::string_view targetType);
    [[nodiscard]] bool readBool();
    [[nodiscard]] float readFloat();
    [[nodiscard]] double readDouble();
    [[nodiscard]] long double readLongDouble();
    [[nodiscard]] std::string readString();
    [[nodiscard]] std::vector<std::byte> readBytes();

    std::reference_wrapper<std::istream> mStream;
    BinaryEncoding mBinaryEncoding = BinaryEncoding::Base64;
    std::unique_ptr<detail::YamlNode> mRoot;
    bool mParsed = false;
    detail::YamlNode const* mCurrentNode = nullptr;
    std::vector<Frame> mFrames;
    bool mUnwrappingSome = false;
    std::size_t mRemainingSomeDepth = 0;
    int mInitialUncaughtExceptions = 0;
};

} // namespace morpheus::serialisation
