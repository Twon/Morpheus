#include "morpheus/core/serialisation/msgpack_writer.hpp"

#include "morpheus/core/serialisation/exceptions.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace morpheus::serialisation
{

namespace
{

constexpr std::uint8_t kTagNil = 0xC0U;
constexpr std::uint8_t kTagFalse = 0xC2U;
constexpr std::uint8_t kTagTrue = 0xC3U;
constexpr std::uint8_t kTagBin8 = 0xC4U;
constexpr std::uint8_t kTagBin16 = 0xC5U;
constexpr std::uint8_t kTagBin32 = 0xC6U;
constexpr std::uint8_t kTagFloat32 = 0xCAU;
constexpr std::uint8_t kTagFloat64 = 0xCBU;
constexpr std::uint8_t kTagUint8 = 0xCCU;
constexpr std::uint8_t kTagUint16 = 0xCDU;
constexpr std::uint8_t kTagUint32 = 0xCEU;
constexpr std::uint8_t kTagUint64 = 0xCFU;
constexpr std::uint8_t kTagInt8 = 0xD0U;
constexpr std::uint8_t kTagInt16 = 0xD1U;
constexpr std::uint8_t kTagInt32 = 0xD2U;
constexpr std::uint8_t kTagInt64 = 0xD3U;
constexpr std::uint8_t kTagFixExt1 = 0xD4U;
constexpr std::uint8_t kTagStr8 = 0xD9U;
constexpr std::uint8_t kTagStr16 = 0xDAU;
constexpr std::uint8_t kTagStr32 = 0xDBU;
constexpr std::uint8_t kTagArray16 = 0xDCU;
constexpr std::uint8_t kTagArray32 = 0xDDU;
constexpr std::uint8_t kTagMap16 = 0xDEU;
constexpr std::uint8_t kTagMap32 = 0xDFU;

constexpr std::uint8_t kTagFixMapPrefix = 0x80U;
constexpr std::uint8_t kTagFixArrayPrefix = 0x90U;
constexpr std::uint8_t kTagFixStrPrefix = 0xA0U;

constexpr std::uint8_t kNestedNullExtType = 0x01U;

template <typename Unsigned>
[[nodiscard]] constexpr Unsigned toBigEndian(Unsigned const value) noexcept
{
    if constexpr (std::endian::native == std::endian::little)
        return std::byteswap(value);
    else
        return value;
}

} // namespace

MsgPackWriter::MsgPackWriter(std::ostream& stream) noexcept
    : mStream(stream)
    , mInitialUncaughtExceptions(std::uncaught_exceptions())
{}

void MsgPackWriter::emitByte(std::uint8_t const byte)
{
    auto const b = static_cast<std::byte>(byte);
    emitBytes(std::span<std::byte const>(&b, 1));
}

void MsgPackWriter::emitBytes(std::span<std::byte const> const bytes)
{
    if (bytes.empty())
        return;

    for (auto it = mFrames.rbegin(); it != mFrames.rend(); ++it)
    {
        if (it->buffered)
        {
            it->buffer.insert(it->buffer.end(), bytes.begin(), bytes.end());
            return;
        }
    }

    auto const written =
        static_cast<std::size_t>(mStream.rdbuf()->sputn(reinterpret_cast<char const*>(bytes.data()), static_cast<std::streamsize>(bytes.size())));
    if (written != bytes.size())
        throwMsgPackException("Error writing data to MessagePack stream. Attempted to write {} bytes, but only {} bytes were written.", bytes.size(), written);
}

void MsgPackWriter::writeBigEndian16(std::uint16_t const value)
{
    auto const be = toBigEndian(value);
    emitBytes(std::as_bytes(std::span(&be, 1)));
}

void MsgPackWriter::writeBigEndian32(std::uint32_t const value)
{
    auto const be = toBigEndian(value);
    emitBytes(std::as_bytes(std::span(&be, 1)));
}

void MsgPackWriter::writeBigEndian64(std::uint64_t const value)
{
    auto const be = toBigEndian(value);
    emitBytes(std::as_bytes(std::span(&be, 1)));
}

void MsgPackWriter::writeHeader32(std::uint8_t const tag32, std::size_t const size, std::string_view const kind)
{
    if (size > std::numeric_limits<std::uint32_t>::max())
        throwMsgPackException("MessagePack {} length {} exceeds maximum 32-bit length.", kind, size);
    emitByte(tag32);
    writeBigEndian32(static_cast<std::uint32_t>(size));
}

void MsgPackWriter::writeUnsigned(std::uint64_t const value)
{
    if (value <= 0x7FU)
        emitByte(static_cast<std::uint8_t>(value));
    else
        writeUnsignedMultiByte(value);
}

void MsgPackWriter::writeUnsignedMultiByte(std::uint64_t const value)
{
    if (value <= 0xFFU)
    {
        std::array<std::byte, 2> const buf{static_cast<std::byte>(kTagUint8), static_cast<std::byte>(value)};
        emitBytes(buf);
    }
    else if (value <= 0xFFFFU)
    {
        emitByte(kTagUint16);
        writeBigEndian16(static_cast<std::uint16_t>(value));
    }
    else if (value <= 0xFFFFFFFFU)
    {
        emitByte(kTagUint32);
        writeBigEndian32(static_cast<std::uint32_t>(value));
    }
    else
    {
        emitByte(kTagUint64);
        writeBigEndian64(value);
    }
}

void MsgPackWriter::writeSigned(std::int64_t const value)
{
    if (value > 0x7F)
    {
        writeUnsignedMultiByte(static_cast<std::uint64_t>(value));
    }
    else if (value >= -32)
    {
        emitByte(static_cast<std::uint8_t>(static_cast<std::int8_t>(value)));
    }
    else if (value >= std::numeric_limits<std::int8_t>::min())
    {
        std::array<std::byte, 2> const buf{static_cast<std::byte>(kTagInt8), static_cast<std::byte>(static_cast<std::uint8_t>(value))};
        emitBytes(buf);
    }
    else if (value >= std::numeric_limits<std::int16_t>::min())
    {
        emitByte(kTagInt16);
        writeBigEndian16(static_cast<std::uint16_t>(static_cast<std::int16_t>(value)));
    }
    else if (value >= std::numeric_limits<std::int32_t>::min())
    {
        emitByte(kTagInt32);
        writeBigEndian32(static_cast<std::uint32_t>(static_cast<std::int32_t>(value)));
    }
    else
    {
        emitByte(kTagInt64);
        writeBigEndian64(static_cast<std::uint64_t>(value));
    }
}

void MsgPackWriter::writeStringPayload(std::string_view const value)
{
    auto const length = value.size();
    if (length <= 31U)
    {
        emitByte(static_cast<std::uint8_t>(kTagFixStrPrefix | length));
    }
    else if (length <= 0xFFU)
    {
        std::array<std::byte, 2> const buf{static_cast<std::byte>(kTagStr8), static_cast<std::byte>(length)};
        emitBytes(buf);
    }
    else if (length <= 0xFFFFU)
    {
        emitByte(kTagStr16);
        writeBigEndian16(static_cast<std::uint16_t>(length));
    }
    else
    {
        writeHeader32(kTagStr32, length, "string");
    }

    emitBytes(std::as_bytes(std::span(value.data(), value.size())));
}

void MsgPackWriter::writeArrayHeader(std::size_t const size)
{
    if (size <= 15U)
    {
        emitByte(static_cast<std::uint8_t>(kTagFixArrayPrefix | size));
    }
    else if (size <= 0xFFFFU)
    {
        emitByte(kTagArray16);
        writeBigEndian16(static_cast<std::uint16_t>(size));
    }
    else
    {
        writeHeader32(kTagArray32, size, "array");
    }
}

void MsgPackWriter::writeMapHeader(std::size_t const count)
{
    if (count <= 15U)
    {
        emitByte(static_cast<std::uint8_t>(kTagFixMapPrefix | count));
    }
    else if (count <= 0xFFFFU)
    {
        emitByte(kTagMap16);
        writeBigEndian16(static_cast<std::uint16_t>(count));
    }
    else
    {
        writeHeader32(kTagMap32, count, "map");
    }
}

void MsgPackWriter::recordElementComplete() noexcept
{
    if (!mFrames.empty() && mFrames.back().kind == Frame::Kind::Sequence && mFrames.back().buffered)
        ++mFrames.back().count;
}

void MsgPackWriter::beginComposite()
{
    mConsecutiveNonNullables = 0;
    mFrames.push_back(Frame{Frame::Kind::Composite, true, 0, {}});
}

void MsgPackWriter::endComposite()
{
    if (std::uncaught_exceptions() > mInitialUncaughtExceptions)
    {
        if (!mFrames.empty() && mFrames.back().kind == Frame::Kind::Composite)
            mFrames.pop_back();
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwMsgPackException("endComposite() called without a matching beginComposite().");

    auto frame = std::move(mFrames.back());
    mFrames.pop_back();
    writeMapHeader(frame.count);
    emitBytes(frame.buffer);
    recordElementComplete();
}

void MsgPackWriter::beginValue(std::string_view const key)
{
    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwMsgPackException("beginValue() called outside of a composite.");

    ++mFrames.back().count;
    writeStringPayload(key);
}

void MsgPackWriter::endValue() noexcept {}

void MsgPackWriter::beginSequence(std::optional<std::size_t> const size)
{
    mConsecutiveNonNullables = 0;
    if (size.has_value())
    {
        writeArrayHeader(*size);
        mFrames.push_back(Frame{Frame::Kind::Sequence, false, 0, {}});
    }
    else
    {
        mFrames.push_back(Frame{Frame::Kind::Sequence, true, 0, {}});
    }
}

void MsgPackWriter::endSequence()
{
    if (std::uncaught_exceptions() > mInitialUncaughtExceptions)
    {
        if (!mFrames.empty() && mFrames.back().kind == Frame::Kind::Sequence)
            mFrames.pop_back();
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
        throwMsgPackException("endSequence() called without a matching beginSequence().");

    auto frame = std::move(mFrames.back());
    mFrames.pop_back();
    if (frame.buffered)
    {
        writeArrayHeader(frame.count);
        emitBytes(frame.buffer);
    }
    recordElementComplete();
}

void MsgPackWriter::beginNullable(bool const null)
{
    if (null)
    {
        if (mConsecutiveNonNullables == 0)
        {
            emitByte(kTagNil);
        }
        else
        {
            if (mConsecutiveNonNullables > std::numeric_limits<std::uint8_t>::max())
                throwMsgPackException("Nested nullable depth {} exceeds maximum supported depth of 255.", mConsecutiveNonNullables);
            std::array<std::byte, 3> const buf{
                static_cast<std::byte>(kTagFixExt1),
                static_cast<std::byte>(kNestedNullExtType),
                static_cast<std::byte>(static_cast<std::uint8_t>(mConsecutiveNonNullables)),
            };
            mConsecutiveNonNullables = 0;
            emitBytes(buf);
        }
        recordElementComplete();
    }
    else
    {
        ++mConsecutiveNonNullables;
    }
}

void MsgPackWriter::endNullable() noexcept
{
    mConsecutiveNonNullables = 0;
}

void MsgPackWriter::write(bool const value)
{
    mConsecutiveNonNullables = 0;
    emitByte(value ? kTagTrue : kTagFalse);
    recordElementComplete();
}

void MsgPackWriter::write(std::byte const value)
{
    write(std::to_integer<std::uint8_t>(value));
}

void MsgPackWriter::write(std::uint8_t const value)
{
    mConsecutiveNonNullables = 0;
    writeUnsigned(value);
    recordElementComplete();
}

void MsgPackWriter::write(std::int8_t const value)
{
    mConsecutiveNonNullables = 0;
    writeSigned(value);
    recordElementComplete();
}

void MsgPackWriter::write(std::uint16_t const value)
{
    mConsecutiveNonNullables = 0;
    writeUnsigned(value);
    recordElementComplete();
}

void MsgPackWriter::write(std::int16_t const value)
{
    mConsecutiveNonNullables = 0;
    writeSigned(value);
    recordElementComplete();
}

void MsgPackWriter::write(std::uint32_t const value)
{
    mConsecutiveNonNullables = 0;
    writeUnsigned(value);
    recordElementComplete();
}

void MsgPackWriter::write(std::int32_t const value)
{
    mConsecutiveNonNullables = 0;
    writeSigned(value);
    recordElementComplete();
}

void MsgPackWriter::write(std::uint64_t const value)
{
    mConsecutiveNonNullables = 0;
    writeUnsigned(value);
    recordElementComplete();
}

void MsgPackWriter::write(std::int64_t const value)
{
    mConsecutiveNonNullables = 0;
    writeSigned(value);
    recordElementComplete();
}

void MsgPackWriter::write(float const value)
{
    mConsecutiveNonNullables = 0;
    emitByte(kTagFloat32);
    writeBigEndian32(std::bit_cast<std::uint32_t>(value));
    recordElementComplete();
}

void MsgPackWriter::write(double const value)
{
    mConsecutiveNonNullables = 0;
    emitByte(kTagFloat64);
    writeBigEndian64(std::bit_cast<std::uint64_t>(value));
    recordElementComplete();
}

void MsgPackWriter::write(std::string_view const value)
{
    mConsecutiveNonNullables = 0;
    writeStringPayload(value);
    recordElementComplete();
}

void MsgPackWriter::write(std::span<std::byte const> const value)
{
    mConsecutiveNonNullables = 0;
    auto const length = value.size();
    if (length <= 0xFFU)
    {
        std::array<std::byte, 2> const buf{static_cast<std::byte>(kTagBin8), static_cast<std::byte>(length)};
        emitBytes(buf);
    }
    else if (length <= 0xFFFFU)
    {
        emitByte(kTagBin16);
        writeBigEndian16(static_cast<std::uint16_t>(length));
    }
    else
    {
        writeHeader32(kTagBin32, length, "binary");
    }

    emitBytes(value);
    recordElementComplete();
}

} // namespace morpheus::serialisation
