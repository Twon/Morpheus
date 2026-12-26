#include "morpheus/core/serialisation/xml_reader.hpp"

#include <cerrno>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <istream>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace morpheus::serialisation
{

namespace
{

using Traits = std::istream::traits_type;

[[nodiscard]] constexpr bool isAsciiWhitespace(char const ch) noexcept
{
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

[[nodiscard]] constexpr bool isTagDelimiter(char const ch) noexcept
{
    return isAsciiWhitespace(ch) || ch == '>' || ch == '/' || ch == '=';
}

[[nodiscard]] std::string unescapeXml(std::string_view const input)
{
    constexpr int kDecimalBase = 10;
    constexpr int kHexBase = 16;
    constexpr unsigned int kMaxByteCodepoint = 0xFFU;

    std::string out;
    std::size_t pos = 0;
    while (pos != input.size())
    {
        auto const ampPos = input.find('&', pos);
        if (ampPos == std::string_view::npos)
        {
            out.append(input.substr(pos));
            break;
        }

        out.append(input.substr(pos, ampPos - pos));
        pos = ampPos + 1;

        auto const semiPos = input.find(';', pos);
        if (semiPos == std::string_view::npos)
            throwXmlException("Unterminated XML entity reference in '{}'.", input);

        std::string_view const entity = input.substr(pos, semiPos - pos);
        pos = semiPos + 1;

        if (entity == "amp")
        {
            out.push_back('&');
        }
        else if (entity == "lt")
        {
            out.push_back('<');
        }
        else if (entity == "gt")
        {
            out.push_back('>');
        }
        else if (entity == "quot")
        {
            out.push_back('"');
        }
        else if (entity == "apos")
        {
            out.push_back('\'');
        }
        else if (entity.starts_with('#'))
        {
            std::string_view digits = entity.substr(1);
            int base = kDecimalBase;
            if (digits.starts_with('x') || digits.starts_with('X'))
            {
                base = kHexBase;
                digits.remove_prefix(1);
            }
            if (digits.empty())
                throwXmlException("Empty numeric character reference '&#{};'.", entity.substr(1));

            unsigned int codepoint = 0;
            auto const* const begin = digits.data();
            auto const* const end = digits.data() + digits.size();
            auto const res = std::from_chars(begin, end, codepoint, base);
            if (res.ec != std::errc{} || res.ptr != end || codepoint > kMaxByteCodepoint)
                throwXmlException("Invalid numeric character reference '&{};'.", entity);
            out.push_back(static_cast<char>(codepoint));
        }
        else
        {
            throwXmlException("Unknown XML entity reference '&{};'.", entity);
        }
    }
    return out;
}

void skipProcessingInstruction(std::streambuf& buf)
{
    (void)buf.sbumpc();
    int prev = 0;
    while (true)
    {
        int const c = buf.sbumpc();
        if (c == Traits::eof())
            throwXmlException("Unterminated XML processing instruction.");
        if (prev == '?' && c == '>')
            return;
        prev = c;
    }
}

void skipComment(std::streambuf& buf)
{
    (void)buf.sbumpc();
    if (buf.sbumpc() != '-' || buf.sbumpc() != '-')
        throwXmlException("Unsupported XML declaration or malformed comment.");

    int prev2 = 0;
    int prev1 = 0;
    while (true)
    {
        int const c = buf.sbumpc();
        if (c == Traits::eof())
            throwXmlException("Unterminated XML comment.");
        if (prev2 == '-' && prev1 == '-' && c == '>')
            return;
        prev2 = prev1;
        prev1 = c;
    }
}

[[nodiscard]] std::string readXmlName(std::streambuf& buf)
{
    std::string name;
    int ch = buf.sgetc();
    while (ch != Traits::eof() && !isTagDelimiter(static_cast<char>(ch)))
    {
        name.push_back(static_cast<char>(ch));
        ch = buf.snextc();
    }
    return name;
}

template <std::floating_point Float>
[[nodiscard]] Float parseFloatingPointToken(std::string const& token)
{
    if (token == "NaN")
        return std::numeric_limits<Float>::quiet_NaN();
    if (token == "Infinity")
        return std::numeric_limits<Float>::infinity();
    if (token == "-Infinity")
        return -std::numeric_limits<Float>::infinity();

#if defined(__cpp_lib_to_chars) && (__cpp_lib_to_chars >= 201611L)
    Float value{};
    auto const* const begin = token.data();
    auto const* const end = token.data() + token.size();
    auto const result = std::from_chars(begin, end, value);
    if (result.ec != std::errc{} || result.ptr != end)
        throwXmlException("Unable to convert '{}' to floating point representation.", token);
    return value;
#else
    if (token.empty() || isAsciiWhitespace(token.front()))
        throwXmlException("Unable to convert '{}' to floating point representation.", token);
    errno = 0;
    char* endPtr = nullptr;
    Float value{};
    if constexpr (std::same_as<Float, float>)
        value = std::strtof(token.c_str(), &endPtr);
    else
        value = std::strtod(token.c_str(), &endPtr);
    if (errno == ERANGE || endPtr != token.c_str() + token.size())
        throwXmlException("Unable to convert '{}' to floating point representation.", token);
    return value;
#endif
}

} // namespace

XmlReader::XmlReader(std::istream& stream, BinaryEncoding const binaryEncoding) noexcept
    : mStream(stream)
    , mBinaryEncoding(binaryEncoding)
{}

void XmlReader::skipWhitespace()
{
    auto* const buf = mStream.get().rdbuf();
    int ch = buf->sgetc();
    while (ch != Traits::eof() && isAsciiWhitespace(static_cast<char>(ch)))
        ch = buf->snextc();
}

void XmlReader::skipPrologAndComments()
{
    auto* const buf = mStream.get().rdbuf();
    while (true)
    {
        skipWhitespace();
        if (buf->sgetc() != '<')
            return;

        // Consume '<' to inspect the following character; if it is a normal tag, putback '<'.
        (void)buf->sbumpc();
        int const second = buf->sgetc();
        if (second == '?')
        {
            skipProcessingInstruction(*buf);
            continue;
        }

        if (second == '!')
        {
            skipComment(*buf);
            continue;
        }

        // Normal opening or closing tag: restore '<' and return.
        if (buf->sputbackc('<') == Traits::eof())
            throwXmlException("Failed to rewind XML stream.");
        return;
    }
}

void XmlReader::readTagAttribute(Tag& tag)
{
    auto* const buf = mStream.get().rdbuf();
    std::string const attrName = readXmlName(*buf);
    if (attrName.empty())
        throwXmlException("Expected attribute name in XML tag '<{}'.", tag.name);

    skipWhitespace();
    if (buf->sbumpc() != '=')
        throwXmlException("Expected '=' after attribute '{}' in XML tag '<{}'.", attrName, tag.name);
    skipWhitespace();

    int const quote = buf->sbumpc();
    if (quote != '"' && quote != '\'')
        throwXmlException("Expected quote for attribute '{}' in XML tag '<{}'.", attrName, tag.name);

    std::string rawAttrValue;
    while (true)
    {
        int const valCh = buf->sbumpc();
        if (valCh == Traits::eof())
            throwXmlException("Unterminated attribute '{}' in XML tag '<{}'.", attrName, tag.name);
        if (valCh == quote)
            break;
        rawAttrValue.push_back(static_cast<char>(valCh));
    }

    std::string attrValue = unescapeXml(rawAttrValue);
    if (attrName == "key")
    {
        tag.keyAttr = std::move(attrValue);
    }
    else if (attrName == "nil")
    {
        if (attrValue == "true")
            tag.isNil = true;
        else if (attrValue == "false")
            tag.isNil = false;
        else
            throwXmlException("Invalid nil attribute value '{}'.", attrValue);
    }
    else if (attrName == "some")
    {
        std::size_t depth = 0;
        auto const* const begin = attrValue.data();
        auto const* const end = attrValue.data() + attrValue.size();
        auto const res = std::from_chars(begin, end, depth);
        if (res.ec != std::errc{} || res.ptr != end || depth == 0)
            throwXmlException("Invalid some attribute value '{}'.", attrValue);
        tag.someDepth = depth;
    }
}

XmlReader::Tag XmlReader::readTag()
{
    skipPrologAndComments();
    auto* const buf = mStream.get().rdbuf();

    int const open = buf->sbumpc();
    if (open == Traits::eof())
        throwXmlException("Unexpected end of XML stream.");
    if (open != '<')
        throwXmlException("Expected '<' to start XML tag, but encountered '{}'.", static_cast<char>(open));

    Tag tag;
    if (buf->sgetc() == '/')
    {
        tag.isEnd = true;
        (void)buf->sbumpc();
    }

    tag.name = readXmlName(*buf);
    if (tag.name.empty())
        throwXmlException("Empty XML tag name.");

    if (tag.isEnd)
    {
        skipWhitespace();
        if (buf->sbumpc() != '>')
            throwXmlException("Expected '>' to close XML end tag '</{}>'.", tag.name);
        return tag;
    }

    while (true)
    {
        skipWhitespace();
        int const next = buf->sgetc();
        if (next == Traits::eof())
            throwXmlException("Unterminated XML opening tag '<{}'.", tag.name);
        if (next == '>')
        {
            (void)buf->sbumpc();
            return tag;
        }
        if (next == '/')
        {
            (void)buf->sbumpc();
            if (buf->sbumpc() != '>')
                throwXmlException("Expected '>' after '/' in self-closing XML tag '<{}'.", tag.name);
            tag.isSelfClosing = true;
            return tag;
        }
        readTagAttribute(tag);
    }
}

XmlReader::Tag& XmlReader::peekTag()
{
    if (!mPeekedTag.has_value())
        mPeekedTag = readTag();
    return *mPeekedTag;
}

XmlReader::Tag XmlReader::takeTag()
{
    if (!mPeekedTag.has_value())
        return readTag();
    auto tag = std::move(*mPeekedTag);
    mPeekedTag.reset();
    return tag;
}

void XmlReader::validateExpectedElement(Tag const& tag) const
{
    if (tag.isEnd)
        throwXmlException("Expected opening XML element, but encountered closing tag '</{}>'.", tag.name);

    if (mFrames.empty())
        return;

    if (mFrames.back().kind == Frame::Kind::Composite)
    {
        if (!mExpectedKey.has_value())
            throwXmlException("Attempted to read composite value without a preceding beginValue(key).");

        std::string_view const actualKey = tag.keyAttr.has_value() ? std::string_view(*tag.keyAttr) : std::string_view(tag.name);
        if (actualKey != *mExpectedKey)
            throwXmlException("Expected key '{}' does not match actual key '{}'.", *mExpectedKey, actualKey);
        return;
    }

    if (tag.name != "item")
        throwXmlException("Expected sequence element '<item>', but encountered '<{}>'.", tag.name);
}

void XmlReader::expectClosingTag(std::string_view const expectedName)
{
    auto const endTag = takeTag();
    if (!endTag.isEnd)
        throwXmlException("Expected closing tag '</{}>', but encountered opening tag '<{}>'.", expectedName, endTag.name);
    if (endTag.name != expectedName)
        throwXmlException("Mismatched closing tag: expected '</{}>', but encountered '</{}>'.", expectedName, endTag.name);
}

std::string XmlReader::readScalarText()
{
    validateExpectedElement(peekTag());
    auto const tag = takeTag();
    mExpectedKey.reset();

    if (tag.isNil)
        throwXmlException("Expected scalar value, but encountered nil element '<{}>'.", tag.name);

    if (tag.isSelfClosing)
        return {};

    auto* const buf = mStream.get().rdbuf();
    std::string raw;
    int ch = buf->sgetc();
    while (ch != Traits::eof() && static_cast<char>(ch) != '<')
    {
        raw.push_back(static_cast<char>(ch));
        ch = buf->snextc();
    }

    if (ch == Traits::eof())
        throwXmlException("Unexpected end of XML stream while reading text for '<{}>'.", tag.name);

    expectClosingTag(tag.name);
    return unescapeXml(raw);
}

float XmlReader::readFloat()
{
    return parseFloatingPointToken<float>(readScalarText());
}

double XmlReader::readDouble()
{
    return parseFloatingPointToken<double>(readScalarText());
}

std::vector<std::byte> XmlReader::readBytes()
{
    auto const encoded = readScalarText();
    try
    {
        return decodeBinary(encoded, mBinaryEncoding);
    }
    catch (std::exception const& e)
    {
        throwXmlException("Failed to decode binary string: {}", e.what());
    }
}

bool XmlReader::isAtEndSequence()
{
    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
        return true;

    if (mFrames.back().selfClosing)
        return true;

    return peekTag().isEnd;
}

void XmlReader::beginComposite()
{
    validateExpectedElement(peekTag());
    auto tag = takeTag();
    mExpectedKey.reset();

    if (tag.isNil)
        throwXmlException("Expected composite, but encountered nil element '<{}>'.", tag.name);

    mFrames.push_back(Frame{Frame::Kind::Composite, std::move(tag.name), tag.isSelfClosing});
}

void XmlReader::endComposite()
{
    if (std::uncaught_exceptions() > 0)
    {
        while (!mFrames.empty() && mFrames.back().kind != Frame::Kind::Composite)
            mFrames.pop_back();
        if (!mFrames.empty())
            mFrames.pop_back();
        mExpectedKey.reset();
        mRemainingSome = 0;
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwXmlException("endComposite() called without a matching beginComposite().");

    auto const frame = std::move(mFrames.back());
    mFrames.pop_back();
    if (!frame.selfClosing)
        expectClosingTag(frame.tag);
}

void XmlReader::beginValue(std::string_view const key)
{
    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwXmlException("beginValue() called outside of a composite.");

    if (mFrames.back().selfClosing)
        throwXmlException("Cannot read key '{}' from an empty composite.", key);

    mExpectedKey = std::string(key);
}

void XmlReader::endValue() {}

std::optional<std::size_t> XmlReader::beginSequence()
{
    validateExpectedElement(peekTag());
    auto tag = takeTag();
    mExpectedKey.reset();

    if (tag.isNil)
        throwXmlException("Expected sequence, but encountered nil element '<{}>'.", tag.name);

    mFrames.push_back(Frame{Frame::Kind::Sequence, std::move(tag.name), tag.isSelfClosing});
    return std::nullopt;
}

void XmlReader::endSequence()
{
    if (std::uncaught_exceptions() > 0)
    {
        while (!mFrames.empty() && mFrames.back().kind != Frame::Kind::Sequence)
            mFrames.pop_back();
        if (!mFrames.empty())
            mFrames.pop_back();
        mExpectedKey.reset();
        mRemainingSome = 0;
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
        throwXmlException("endSequence() called without a matching beginSequence().");

    auto const frame = std::move(mFrames.back());
    mFrames.pop_back();
    if (!frame.selfClosing)
        expectClosingTag(frame.tag);
}

bool XmlReader::beginNullable()
{
    if (mRemainingSome != 0)
    {
        --mRemainingSome;
        return false;
    }

    auto& tag = peekTag();
    validateExpectedElement(tag);

    if (!tag.isNil)
        return false;

    if (tag.someDepth != 0)
    {
        mRemainingSome = tag.someDepth - 1;
        tag.someDepth = 0;
        return false;
    }

    auto const consumed = takeTag();
    mExpectedKey.reset();
    if (!consumed.isSelfClosing)
        expectClosingTag(consumed.name);
    return true;
}

void XmlReader::endNullable() {}

} // namespace morpheus::serialisation
