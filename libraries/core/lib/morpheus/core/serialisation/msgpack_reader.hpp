#pragma once

#include "morpheus/core/base/export.hpp"
#include "morpheus/core/concurrency/generator.hpp"
#include "morpheus/core/serialisation/concepts/reader_archetype.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <istream>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace morpheus::serialisation
{

/// \class MsgPackReader
///     Implements the concept Reader for streaming MessagePack binary deserialisation.
class MORPHEUSCORE_EXPORT MsgPackReader
{
public:
    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::isTextual()
    static constexpr bool isTextual() noexcept { return false; }

    /// Construct a MessagePack reader from an input stream.
    /// \param[in] stream The input stream to read from. This must outlive the reader as it is held by reference.
    explicit MsgPackReader(std::istream& stream) noexcept;

    MsgPackReader(MsgPackReader const&) = delete;
    MsgPackReader& operator=(MsgPackReader const&) = delete;

    MsgPackReader(MsgPackReader&&) noexcept = default;
    MsgPackReader& operator=(MsgPackReader&&) noexcept = default;

    ~MsgPackReader() = default;

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::beginComposite()
    void beginComposite();

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::endComposite()
    void endComposite();

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::beginValue(std::string_view const)
    void beginValue(std::string_view key);

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::endValue()
    void endValue() noexcept;

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::beginSequence()
    std::optional<std::size_t> beginSequence();

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::endSequence()
    void endSequence();

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::beginNullable()
    bool beginNullable();

    /// \copydoc morpheus::serialisation::concepts::ReaderArchetype::endNullable()
    void endNullable() noexcept;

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
        using RangeInt = std::conditional_t<std::is_signed_v<Integer>, std::make_signed_t<Integer>, std::make_unsigned_t<Integer>>;
        auto const parsed = readIntegerValue();
        if (parsed.isSigned)
        {
            if (!std::in_range<RangeInt>(parsed.signedValue))
                throwMsgPackException("MessagePack integer {} is out of range for target type.", parsed.signedValue);
            return static_cast<Integer>(parsed.signedValue);
        }
        if (!std::in_range<RangeInt>(parsed.unsignedValue))
            throwMsgPackException("MessagePack unsigned integer {} is out of range for target type.", parsed.unsignedValue);
        return static_cast<Integer>(parsed.unsignedValue);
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
        if (!size)
            throwMsgPackException("MessagePack sequences must have a known size.");

        for (std::size_t i = 0; i < *size; ++i)
            co_yield readOne();
    }
    // clang-format on

private:
    struct IntegerValue
    {
        bool isSigned = false;
        std::int64_t signedValue = 0;
        std::uint64_t unsignedValue = 0;
    };

    struct Frame
    {
        enum class Kind : std::uint8_t
        {
            Composite,
            Sequence
        };

        Kind kind = Kind::Composite;
        std::size_t remaining = 0;
    };

    [[nodiscard]] std::uint8_t peekByte();
    [[nodiscard]] std::uint8_t readByte();
    void readExact(char* dest, std::size_t count);
    [[nodiscard]] std::uint16_t readBigEndian16();
    [[nodiscard]] std::uint32_t readBigEndian32();
    [[nodiscard]] std::uint64_t readBigEndian64();

    void ensureNoPendingNull() const;
    void consumeSequenceElement();
    void beginValueRead();

    [[nodiscard]] bool readBool();
    [[nodiscard]] IntegerValue readIntegerValue();
    [[nodiscard]] IntegerValue decodeIntegerFromTag(std::uint8_t tag);
    [[nodiscard]] float readFloat();
    [[nodiscard]] double readDouble();
    [[nodiscard]] std::string readString();
    [[nodiscard]] std::vector<std::byte> readBytes();

    template <typename Container>
    [[nodiscard]] Container readChunkedBytes(std::size_t length);

    std::reference_wrapper<std::istream> mStream;
    std::optional<std::uint8_t> mPeekedByte;
    std::vector<Frame> mFrames;
    std::size_t mPendingNullDepth = 0;
    int mInitialUncaughtExceptions = 0;
};

} // namespace morpheus::serialisation
