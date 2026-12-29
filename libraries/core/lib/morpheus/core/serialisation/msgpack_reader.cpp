#include "morpheus/core/serialisation/msgpack_reader.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <istream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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

constexpr std::uint8_t kNestedNullExtType = 0x01U;

template <typename Unsigned>
[[nodiscard]] constexpr Unsigned fromBigEndian(Unsigned const value) noexcept
{
    if constexpr (std::endian::native == std::endian::little)
        return std::byteswap(value);
    else
        return value;
}

[[nodiscard]] constexpr bool isIntegerTag(std::uint8_t const tag) noexcept
{
    return tag <= 0x7FU || tag >= 0xE0U || (tag >= kTagUint8 && tag <= kTagInt64);
}

} // namespace

MsgPackReader::MsgPackReader(std::istream& stream) noexcept
    : mStream(stream)
    , mInitialUncaughtExceptions(std::uncaught_exceptions())
{}

void MsgPackReader::ensureNoPendingNull() const
{
    if (mPendingNullDepth > 0)
        throwMsgPackException("Expected nested nullable value, but non-nullable read was requested.");
}

void MsgPackReader::consumeSequenceElement()
{
    if (!mFrames.empty() && mFrames.back().kind == Frame::Kind::Sequence)
    {
        if (mFrames.back().remaining == 0)
            throwMsgPackException("Attempted to read past the end of a MessagePack array.");
        --mFrames.back().remaining;
    }
}

void MsgPackReader::beginValueRead()
{
    ensureNoPendingNull();
    consumeSequenceElement();
}

std::uint8_t MsgPackReader::peekByte()
{
    if (!mPeekedByte.has_value())
    {
        auto const ch = mStream.get().rdbuf()->sbumpc();
        if (ch == std::istream::traits_type::eof())
            throwMsgPackException("Unexpected end of MessagePack stream.");
        mPeekedByte = static_cast<std::uint8_t>(ch);
    }
    return *mPeekedByte;
}

std::uint8_t MsgPackReader::readByte()
{
    if (mPeekedByte.has_value())
    {
        auto const b = *mPeekedByte;
        mPeekedByte.reset();
        return b;
    }

    auto const ch = mStream.get().rdbuf()->sbumpc();
    if (ch == std::istream::traits_type::eof())
        throwMsgPackException("Unexpected end of MessagePack stream.");
    return static_cast<std::uint8_t>(ch);
}

void MsgPackReader::readExact(char* const dest, std::size_t const count)
{
    auto const readSize = static_cast<std::size_t>(mStream.get().rdbuf()->sgetn(dest, static_cast<std::streamsize>(count)));
    if (readSize != count)
        throwMsgPackException("Unexpected end of MessagePack stream. Attempted to read {} bytes, but only {} bytes were read.", count, readSize);
}

std::uint16_t MsgPackReader::readBigEndian16()
{
    std::uint16_t raw = 0;
    readExact(reinterpret_cast<char*>(&raw), sizeof(raw));
    return fromBigEndian(raw);
}

std::uint32_t MsgPackReader::readBigEndian32()
{
    std::uint32_t raw = 0;
    readExact(reinterpret_cast<char*>(&raw), sizeof(raw));
    return fromBigEndian(raw);
}

std::uint64_t MsgPackReader::readBigEndian64()
{
    std::uint64_t raw = 0;
    readExact(reinterpret_cast<char*>(&raw), sizeof(raw));
    return fromBigEndian(raw);
}

template <typename Container>
Container MsgPackReader::readChunkedBytes(std::size_t const length)
{
    constexpr std::size_t chunkSize = 65536;
    Container value;
    std::size_t totalRead = 0;
    while (totalRead != length)
    {
        auto const toRead = std::min(length - totalRead, chunkSize);
        auto const oldSize = value.size();
        value.resize(oldSize + toRead);
        auto const readSize =
            static_cast<std::size_t>(mStream.get().rdbuf()->sgetn(reinterpret_cast<char*>(value.data() + oldSize), static_cast<std::streamsize>(toRead)));
        totalRead += readSize;
        if (readSize != toRead)
            throwMsgPackException("Unexpected end of MessagePack stream. Attempted to read {} bytes, but only {} bytes were read.", length, totalRead);
    }
    return value;
}

void MsgPackReader::beginComposite()
{
    beginValueRead();
    auto const tag = readByte();
    std::size_t count = 0;
    if ((tag & 0xF0U) == 0x80U)
        count = static_cast<std::size_t>(tag & 0x0FU);
    else if (tag == kTagMap16)
        count = readBigEndian16();
    else if (tag == kTagMap32)
        count = readBigEndian32();
    else
        throwMsgPackException("Expected MessagePack map header, but encountered tag 0x{:02X}.", tag);

    mFrames.push_back(Frame{Frame::Kind::Composite, count});
}

void MsgPackReader::endComposite()
{
    if (std::uncaught_exceptions() > mInitialUncaughtExceptions)
    {
        if (!mFrames.empty() && mFrames.back().kind == Frame::Kind::Composite)
            mFrames.pop_back();
        mPendingNullDepth = 0;
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwMsgPackException("endComposite() called without a matching beginComposite().");

    auto const remaining = mFrames.back().remaining;
    mFrames.pop_back();
    if (remaining != 0)
        throwMsgPackException("endComposite() called with {} unread map entries remaining.", remaining);
}

void MsgPackReader::beginValue(std::string_view const key)
{
    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwMsgPackException("beginValue() called outside of a composite.");

    if (mFrames.back().remaining == 0)
        throwMsgPackException("Expected key '{}' in MessagePack map, but no entries remain.", key);

    --mFrames.back().remaining;
    auto const actualKey = readString();
    if (actualKey != key)
        throwMsgPackException("Expected key '{}' does not match actual key '{}'.", key, actualKey);
}

void MsgPackReader::endValue() noexcept {}

std::optional<std::size_t> MsgPackReader::beginSequence()
{
    beginValueRead();
    auto const tag = readByte();
    std::size_t count = 0;
    if ((tag & 0xF0U) == 0x90U)
        count = static_cast<std::size_t>(tag & 0x0FU);
    else if (tag == kTagArray16)
        count = readBigEndian16();
    else if (tag == kTagArray32)
        count = readBigEndian32();
    else
        throwMsgPackException("Expected MessagePack array header, but encountered tag 0x{:02X}.", tag);

    mFrames.push_back(Frame{Frame::Kind::Sequence, count});
    return count;
}

void MsgPackReader::endSequence()
{
    if (std::uncaught_exceptions() > mInitialUncaughtExceptions)
    {
        if (!mFrames.empty() && mFrames.back().kind == Frame::Kind::Sequence)
            mFrames.pop_back();
        mPendingNullDepth = 0;
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
        throwMsgPackException("endSequence() called without a matching beginSequence().");

    auto const remaining = mFrames.back().remaining;
    mFrames.pop_back();
    if (remaining != 0)
        throwMsgPackException("endSequence() called with {} unread array elements remaining.", remaining);
}

bool MsgPackReader::beginNullable()
{
    if (mPendingNullDepth > 0)
    {
        --mPendingNullDepth;
        if (mPendingNullDepth == 0)
        {
            consumeSequenceElement();
            return true;
        }
        return false;
    }

    auto const tag = peekByte();
    if (tag == kTagNil)
    {
        consumeSequenceElement();
        mPeekedByte.reset();
        return true;
    }

    if (tag == kTagFixExt1)
    {
        mPeekedByte.reset();
        auto const extType = readByte();
        auto const depth = readByte();
        if (extType != kNestedNullExtType || depth == 0)
            throwMsgPackException("Unexpected MessagePack extension type 0x{:02X} (depth {}) while reading nullable.", extType, depth);
        mPendingNullDepth = depth;
        return false;
    }

    return false;
}

void MsgPackReader::endNullable() noexcept {}

bool MsgPackReader::readBool()
{
    beginValueRead();
    auto const tag = readByte();
    if (tag == kTagTrue)
        return true;
    if (tag == kTagFalse)
        return false;
    throwMsgPackException("Expected MessagePack boolean, but encountered tag 0x{:02X}.", tag);
}

MsgPackReader::IntegerValue MsgPackReader::decodeIntegerFromTag(std::uint8_t const tag)
{
    if (tag <= 0x7FU)
        return IntegerValue{false, 0, tag};
    if (tag >= 0xE0U)
        return IntegerValue{true, static_cast<std::int8_t>(tag), 0};

    switch (tag)
    {
    case kTagUint8:
        return IntegerValue{false, 0, readByte()};
    case kTagUint16:
        return IntegerValue{false, 0, readBigEndian16()};
    case kTagUint32:
        return IntegerValue{false, 0, readBigEndian32()};
    case kTagUint64:
        return IntegerValue{false, 0, readBigEndian64()};
    case kTagInt8:
        return IntegerValue{true, static_cast<std::int8_t>(readByte()), 0};
    case kTagInt16:
        return IntegerValue{true, static_cast<std::int16_t>(readBigEndian16()), 0};
    case kTagInt32:
        return IntegerValue{true, static_cast<std::int32_t>(readBigEndian32()), 0};
    case kTagInt64:
        return IntegerValue{true, static_cast<std::int64_t>(readBigEndian64()), 0};
    default:
        throwMsgPackException("Expected MessagePack integer, but encountered tag 0x{:02X}.", tag);
    }
}

MsgPackReader::IntegerValue MsgPackReader::readIntegerValue()
{
    beginValueRead();
    return decodeIntegerFromTag(readByte());
}

float MsgPackReader::readFloat()
{
    beginValueRead();
    auto const tag = readByte();
    if (tag == kTagFloat32)
        return std::bit_cast<float>(readBigEndian32());

    if (tag == kTagFloat64)
    {
        auto const value = std::bit_cast<double>(readBigEndian64());
        if (std::isnan(value))
            return std::numeric_limits<float>::quiet_NaN();
        if (std::isinf(value))
            return std::signbit(value) ? -std::numeric_limits<float>::infinity() : std::numeric_limits<float>::infinity();
        if (value < static_cast<double>(std::numeric_limits<float>::lowest()) || value > static_cast<double>(std::numeric_limits<float>::max()))
            throwMsgPackException("MessagePack double {} overflows float.", value);
        return static_cast<float>(value);
    }

    if (isIntegerTag(tag))
    {
        auto const parsed = decodeIntegerFromTag(tag);
        return parsed.isSigned ? static_cast<float>(parsed.signedValue) : static_cast<float>(parsed.unsignedValue);
    }

    throwMsgPackException("Expected MessagePack float, but encountered tag 0x{:02X}.", tag);
}

double MsgPackReader::readDouble()
{
    beginValueRead();
    auto const tag = readByte();
    if (tag == kTagFloat64)
        return std::bit_cast<double>(readBigEndian64());

    if (tag == kTagFloat32)
        return static_cast<double>(std::bit_cast<float>(readBigEndian32()));

    if (isIntegerTag(tag))
    {
        auto const parsed = decodeIntegerFromTag(tag);
        return parsed.isSigned ? static_cast<double>(parsed.signedValue) : static_cast<double>(parsed.unsignedValue);
    }

    throwMsgPackException("Expected MessagePack double, but encountered tag 0x{:02X}.", tag);
}

std::string MsgPackReader::readString()
{
    beginValueRead();
    auto const tag = readByte();
    std::size_t length = 0;
    if ((tag & 0xE0U) == 0xA0U)
        length = static_cast<std::size_t>(tag & 0x1FU);
    else if (tag == kTagStr8)
        length = readByte();
    else if (tag == kTagStr16)
        length = readBigEndian16();
    else if (tag == kTagStr32)
        length = readBigEndian32();
    else
        throwMsgPackException("Expected MessagePack string, but encountered tag 0x{:02X}.", tag);

    return readChunkedBytes<std::string>(length);
}

std::vector<std::byte> MsgPackReader::readBytes()
{
    beginValueRead();
    auto const tag = readByte();
    std::size_t length = 0;
    if (tag == kTagBin8)
        length = readByte();
    else if (tag == kTagBin16)
        length = readBigEndian16();
    else if (tag == kTagBin32)
        length = readBigEndian32();
    else
        throwMsgPackException("Expected MessagePack binary, but encountered tag 0x{:02X}.", tag);

    return readChunkedBytes<std::vector<std::byte>>(length);
}

} // namespace morpheus::serialisation
