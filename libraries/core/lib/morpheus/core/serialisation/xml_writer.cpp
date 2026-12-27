#include "morpheus/core/serialisation/xml_writer.hpp"

#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <string_view>
#include <utility>

namespace morpheus::serialisation
{

namespace
{

[[nodiscard]] constexpr bool isXmlNameStartChar(char const ch) noexcept
{
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_';
}

[[nodiscard]] constexpr bool isXmlNameChar(char const ch) noexcept
{
    return isXmlNameStartChar(ch) || (ch >= '0' && ch <= '9') || ch == '-' || ch == '.';
}

[[nodiscard]] bool isValidXmlName(std::string_view const name) noexcept
{
    if (name.empty() || !isXmlNameStartChar(name.front()))
        return false;

    return std::ranges::all_of(std::next(name.begin()), name.end(), isXmlNameChar);
}

[[nodiscard]] std::string escapeXmlImpl(std::string_view const value, bool const forAttribute)
{
    constexpr unsigned char kFirstPrintableAscii = 0x20U;
    constexpr unsigned char kAsciiDel = 0x7FU;

    std::string out;
    for (char const ch : value)
    {
        auto const uch = static_cast<unsigned char>(ch);
        switch (ch)
        {
        case '&':
            out.append("&amp;");
            break;
        case '<':
            out.append("&lt;");
            break;
        case '>':
            out.append("&gt;");
            break;
        case '"':
            out.append("&quot;");
            break;
        case '\'':
            out.append("&apos;");
            break;
        case '\r':
            out.append("&#x0D;");
            break;
        case '\t':
            if (forAttribute)
                out.append("&#x09;");
            else
                out.push_back(ch);
            break;
        case '\n':
            if (forAttribute)
                out.append("&#x0A;");
            else
                out.push_back(ch);
            break;
        default:
            if (uch < kFirstPrintableAscii)
                throwXmlException("Control character 0x{:02X} is not valid in XML 1.0.", static_cast<unsigned>(uch));
            if (uch == kAsciiDel)
                out.append("&#x7F;");
            else
                out.push_back(ch);
            break;
        }
    }
    return out;
}

[[nodiscard]] std::string escapeXml(std::string_view const value)
{
    return escapeXmlImpl(value, false);
}

[[nodiscard]] std::string escapeXmlAttribute(std::string_view const value)
{
    return escapeXmlImpl(value, true);
}

template <std::floating_point Float>
[[nodiscard]] std::string formatFloat(Float const value)
{
    if (std::isnan(value))
        return "NaN";
    // Use std::signbit rather than value > 0: infinities are never zero, so > vs >= is an equivalent Mull mutant.
    if (std::isinf(value))
        return std::signbit(value) ? "-Infinity" : "Infinity";
    if (value == Float{0})
        return "0";
    return conf::fmt::format("{}", value);
}

} // namespace

XmlWriter::XmlWriter(std::ostream& stream, BinaryEncoding const binaryEncoding) noexcept
    : mStream(stream)
    , mBinaryEncoding(binaryEncoding)
    , mInitialUncaughtExceptions(std::uncaught_exceptions())
{}

void XmlWriter::writeRaw(std::string_view const text)
{
    if (text.empty())
        return;

    auto const written = static_cast<std::size_t>(mStream.rdbuf()->sputn(text.data(), static_cast<std::streamsize>(text.size())));
    if (written != text.size())
        throwXmlException("Error writing data to XML stream. Attempted to write {} bytes, but only {} bytes were written.", text.size(), written);
}

void XmlWriter::writeRawChar(char const c)
{
    if (mStream.rdbuf()->sputc(c) == std::ostream::traits_type::eof())
        throwXmlException("Error writing character to XML stream.");
}

XmlWriter::ElementHeader XmlWriter::resolveNextElement()
{
    if (mFrames.empty())
        return ElementHeader{"root", std::nullopt};

    if (mFrames.back().kind == Frame::Kind::Composite)
    {
        if (!mPendingKey.has_value())
            throwXmlException("Composite field written without a preceding beginValue(key).");

        std::string key = std::move(*mPendingKey);
        mPendingKey.reset();

        if (isValidXmlName(key))
            return ElementHeader{std::move(key), std::nullopt};

        return ElementHeader{"entry", std::move(key)};
    }

    return ElementHeader{"item", std::nullopt};
}

void XmlWriter::writeOpenTagStart(ElementHeader const& header)
{
    writeRawChar('<');
    writeRaw(header.tag);
    if (header.keyAttr.has_value())
    {
        writeRaw(" key=\"");
        writeRaw(escapeXmlAttribute(*header.keyAttr));
        writeRawChar('"');
    }
}

void XmlWriter::writeScalar(std::string_view const content)
{
    mNonNullDepth = 0;
    auto const header = resolveNextElement();
    writeOpenTagStart(header);
    writeRawChar('>');
    writeRaw(content);
    writeRaw("</");
    writeRaw(header.tag);
    writeRawChar('>');
}

void XmlWriter::beginComposite()
{
    mNonNullDepth = 0;
    auto header = resolveNextElement();
    writeOpenTagStart(header);
    writeRawChar('>');
    mFrames.push_back(Frame{Frame::Kind::Composite, std::move(header.tag)});
}

void XmlWriter::endComposite()
{
    if (std::uncaught_exceptions() > mInitialUncaughtExceptions)
    {
        while (!mFrames.empty() && mFrames.back().kind != Frame::Kind::Composite)
            mFrames.pop_back();
        if (!mFrames.empty())
            mFrames.pop_back();
        mPendingKey.reset();
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwXmlException("endComposite() called without a matching beginComposite().");

    std::string const tag = std::move(mFrames.back().tag);
    mFrames.pop_back();
    writeRaw("</");
    writeRaw(tag);
    writeRawChar('>');
}

void XmlWriter::beginValue(std::string_view const key)
{
    mNonNullDepth = 0;
    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwXmlException("beginValue() called outside of a composite.");
    if (mPendingKey.has_value())
        throwXmlException("beginValue() called while previous key '{}' is still pending.", *mPendingKey);
    mPendingKey = std::string(key);
}

void XmlWriter::endValue() {}

void XmlWriter::beginSequence(std::optional<std::size_t>)
{
    mNonNullDepth = 0;
    auto header = resolveNextElement();
    writeOpenTagStart(header);
    writeRawChar('>');
    mFrames.push_back(Frame{Frame::Kind::Sequence, std::move(header.tag)});
}

void XmlWriter::endSequence()
{
    if (std::uncaught_exceptions() > mInitialUncaughtExceptions)
    {
        if (!mFrames.empty() && mFrames.back().kind == Frame::Kind::Sequence)
            mFrames.pop_back();
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
        throwXmlException("endSequence() called without a matching beginSequence().");

    std::string const tag = std::move(mFrames.back().tag);
    mFrames.pop_back();
    writeRaw("</");
    writeRaw(tag);
    writeRawChar('>');
}

void XmlWriter::beginNullable(bool const null)
{
    if (null)
    {
        auto const header = resolveNextElement();
        writeOpenTagStart(header);
        writeRaw(" nil=\"true\"");
        if (mNonNullDepth != 0)
        {
            writeRaw(" some=\"");
            writeRaw(conf::fmt::format("{}", mNonNullDepth));
            writeRawChar('"');
        }
        writeRaw("/>");
        mNonNullDepth = 0;
    }
    else
    {
        ++mNonNullDepth;
    }
}

void XmlWriter::endNullable()
{
    mNonNullDepth = 0;
}

void XmlWriter::write(bool const value)
{
    writeScalar(value ? "true" : "false");
}

void XmlWriter::write(std::byte const value)
{
    write(static_cast<std::uint8_t>(value));
}

void XmlWriter::write(std::uint8_t const value)
{
    writeScalar(conf::fmt::format("{}", value));
}

void XmlWriter::write(std::int8_t const value)
{
    writeScalar(conf::fmt::format("{}", value));
}

void XmlWriter::write(std::uint16_t const value)
{
    writeScalar(conf::fmt::format("{}", value));
}

void XmlWriter::write(std::int16_t const value)
{
    writeScalar(conf::fmt::format("{}", value));
}

void XmlWriter::write(std::uint32_t const value)
{
    writeScalar(conf::fmt::format("{}", value));
}

void XmlWriter::write(std::int32_t const value)
{
    writeScalar(conf::fmt::format("{}", value));
}

void XmlWriter::write(std::uint64_t const value)
{
    writeScalar(conf::fmt::format("{}", value));
}

void XmlWriter::write(std::int64_t const value)
{
    writeScalar(conf::fmt::format("{}", value));
}

void XmlWriter::write(float const value)
{
    writeScalar(formatFloat(value));
}

void XmlWriter::write(double const value)
{
    writeScalar(formatFloat(value));
}

void XmlWriter::write(long double const value)
{
    writeScalar(formatFloat(value));
}

void XmlWriter::write(std::string_view const value)
{
    writeScalar(escapeXml(value));
}

void XmlWriter::write(std::span<std::byte const> const value)
{
    writeScalar(encodeBinary(value, mBinaryEncoding));
}

} // namespace morpheus::serialisation
