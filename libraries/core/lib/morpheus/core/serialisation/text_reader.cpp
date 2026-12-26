#include "morpheus/core/serialisation/text_reader.hpp"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <istream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morpheus::serialisation
{

namespace
{

constexpr std::string_view kTreeBranch = "├─";
constexpr std::string_view kTreeLastBranch = "└─";
constexpr std::string_view kTreeVertical = "│  ";
constexpr std::string_view kTreeSpace = "   ";

[[nodiscard]] constexpr bool isAsciiWhitespace(char const ch) noexcept
{
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

[[nodiscard]] constexpr int parseHexDigit(char const ch) noexcept
{
    if (ch >= '0' && ch <= '9')
        return ch - '0';
    if (ch >= 'A' && ch <= 'F')
        return (ch - 'A') + 10;
    if (ch >= 'a' && ch <= 'f')
        return (ch - 'a') + 10;
    return -1;
}

/// Parse a double-quoted string starting at index 0, advancing pos past the closing quote.
[[nodiscard]] std::string parseQuotedString(std::string_view const input, std::size_t& pos)
{
    // Use exact == / != end checks (invariant: pos <= input.size()) rather than >= / < to avoid
    // equivalent Mull boundary mutants on NUL-terminated string_view buffers.
    if (pos == input.size() || input[pos] != '"')
        throwTextException("Expected opening '\"' for quoted string in '{}'.", input);

    ++pos;
    std::string out;
    while (pos != input.size())
    {
        char const ch = input[pos++];
        if (ch == '"')
            return out;

        if (ch == '\\')
        {
            if (pos == input.size())
                throwTextException("Unterminated escape sequence in quoted string.");
            char const esc = input[pos++];
            switch (esc)
            {
            case '"':
                out.push_back('"');
                break;
            case '\\':
                out.push_back('\\');
                break;
            case 'n':
                out.push_back('\n');
                break;
            case 'r':
                out.push_back('\r');
                break;
            case 't':
                out.push_back('\t');
                break;
            case '0':
                out.push_back('\0');
                break;
            case 'x':
            {
                if (pos + 2 > input.size())
                    throwTextException("Truncated hex escape sequence in quoted string.");
                int const hi = parseHexDigit(input[pos]);
                int const lo = parseHexDigit(input[pos + 1]);
                if (hi < 0 || lo < 0)
                    throwTextException("Invalid hex escape sequence in quoted string.");
                pos += 2;
                out.push_back(static_cast<char>((static_cast<unsigned>(hi) << 4U) | static_cast<unsigned>(lo)));
                break;
            }
            default:
                throwTextException("Unknown escape sequence '\\{}' in quoted string.", esc);
            }
        }
        else
        {
            out.push_back(ch);
        }
    }

    throwTextException("Unterminated quoted string in '{}'.", input);
}

[[nodiscard]] std::string parseFullQuotedString(std::string_view const input)
{
    std::size_t pos = 0;
    auto value = parseQuotedString(input, pos);
    if (pos != input.size())
        throwTextException("Unexpected trailing characters after quoted string in '{}'.", input);
    return value;
}

[[nodiscard]] bool hasValidCompositeKey(std::string_view const content)
{
    std::size_t colonPos = 0;
    if (content.starts_with('"'))
    {
        try
        {
            [[maybe_unused]] auto ignored = parseQuotedString(content, colonPos);
        }
        catch (TextException const&)
        {
            return false;
        }
        if (colonPos == content.size() || content[colonPos] != ':')
            return false;
    }
    else
    {
        colonPos = content.find(':');
        if (colonPos == std::string_view::npos || colonPos == 0)
            return false;
    }

    auto const remainder = content.substr(colonPos + 1);
    return remainder.empty() || remainder.front() == ' ';
}

} // namespace

TextReader::TextReader(std::istream& stream, TextFormat const format, BinaryEncoding const binaryEncoding) noexcept
    : mStream(stream)
    , mFormat(format)
    , mBinaryEncoding(binaryEncoding)
{}

std::size_t TextReader::expectedDepth() const noexcept
{
    return mFrames.empty() ? 0 : mFrames.back().depth + 1;
}

TextReader::ParsedLine TextReader::parseLine(std::string_view rawLine) const
{
    if (!rawLine.empty() && rawLine.back() == '\r')
        rawLine.remove_suffix(1);

    ParsedLine result;
    if (mFormat == TextFormat::Indented)
    {
        std::size_t spaces = 0;
        // Exact != check (invariant: spaces <= rawLine.size()) avoids equivalent Mull <= boundary mutants.
        while (spaces != rawLine.size() && rawLine[spaces] == ' ')
            ++spaces;
        if ((spaces % 2) != 0)
            throwTextException("Invalid indentation ({} spaces); expected a multiple of 2.", spaces);
        result.depth = spaces / 2;
        result.content = std::string(rawLine.substr(spaces));
        result.isBranch = (result.content == "-" || result.content.starts_with("- "));
        return result;
    }

    // TextFormat::Tree
    std::size_t offset = 0;
    while (true)
    {
        auto const remaining = rawLine.substr(offset);
        if (remaining.starts_with(kTreeVertical))
        {
            offset += kTreeVertical.size();
            ++result.depth;
        }
        else if (remaining.starts_with(kTreeSpace))
        {
            offset += kTreeSpace.size();
            ++result.depth;
        }
        else
        {
            break;
        }
    }

    auto remaining = rawLine.substr(offset);
    if (remaining.starts_with(kTreeBranch))
    {
        result.isBranch = true;
        remaining.remove_prefix(kTreeBranch.size());
        if (!remaining.empty())
        {
            if (remaining.front() != ' ')
                throwTextException("Expected space or end of line after tree branch connector in '{}'.", rawLine);
            remaining.remove_prefix(1);
        }
        result.content = std::string(remaining);
    }
    else if (remaining.starts_with(kTreeLastBranch))
    {
        result.isBranch = true;
        remaining.remove_prefix(kTreeLastBranch.size());
        if (!remaining.empty())
        {
            if (remaining.front() != ' ')
                throwTextException("Expected space or end of line after tree branch connector in '{}'.", rawLine);
            remaining.remove_prefix(1);
        }
        result.content = std::string(remaining);
    }
    else
    {
        if (result.depth > 0)
            throwTextException("Expected tree branch connector ('├─' or '└─') in '{}'.", rawLine);
        result.isBranch = false;
        result.content = std::string(remaining);
    }

    return result;
}

std::optional<TextReader::ParsedLine> const& TextReader::peekLine()
{
    if (!mBufferedLine && !mEofReached)
    {
        std::string rawLine;
        if (std::getline(mStream.get(), rawLine))
            mBufferedLine = parseLine(rawLine);
        else if (mStream.get().bad())
            throwTextException("Error reading from text stream.");
        else
            mEofReached = true;
    }
    return mBufferedLine;
}

std::optional<TextReader::ParsedLine> TextReader::takeLine()
{
    auto const& peeked = peekLine();
    if (!peeked)
        return std::nullopt;
    auto line = std::move(*mBufferedLine);
    mBufferedLine.reset();
    return line;
}

void TextReader::ensureItemPrepared()
{
    if (mPreparedValue.has_value())
        return;

    if (!mFrames.empty() && mFrames.back().kind == Frame::Kind::Sequence)
    {
        auto const& frame = mFrames.back();
        if (frame.isEmpty)
            throwTextException("Attempted to read element from an empty sequence.");

        auto line = takeLine();
        if (!line)
            throwTextException("Unexpected end of stream while reading sequence element.");
        if (line->depth != frame.depth || !line->isBranch)
            throwTextException("Expected sequence item at depth {}, but encountered '{}'.", frame.depth, line->content);

        if (mFormat == TextFormat::Indented)
        {
            if (line->content == "-")
                mPreparedValue = std::optional<std::string>{std::nullopt};
            else
                mPreparedValue = std::optional<std::string>{line->content.substr(2)};
        }
        else
        {
            if (line->content.empty())
                mPreparedValue = std::optional<std::string>{std::nullopt};
            else
                mPreparedValue = std::optional<std::string>{std::move(line->content)};
        }
    }
}

bool TextReader::isAtEndSequence()
{
    if (mFormat == TextFormat::Compact)
        return true;

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
        return true;

    auto const& frame = mFrames.back();
    if (frame.isEmpty)
        return true;

    auto const& next = peekLine();
    if (!next)
        return true;

    if (next->depth < frame.depth)
        return true;

    if (next->depth > frame.depth)
        throwTextException("Unexpected deeper line '{}' inside sequence at depth {}.", next->content, frame.depth);

    return !next->isBranch;
}

std::string TextReader::readCompactToken()
{
    auto* const buf = mStream.get().rdbuf();
    using Traits = std::istream::traits_type;

    int ch = buf->sgetc();
    while (ch != Traits::eof() && isAsciiWhitespace(static_cast<char>(ch)))
        ch = buf->snextc();

    if (ch == Traits::eof())
        throwTextException("Unexpected end of compact text stream.");

    std::string token;
    while (ch != Traits::eof() && !isAsciiWhitespace(static_cast<char>(ch)))
    {
        token.push_back(static_cast<char>(ch));
        ch = buf->snextc();
    }
    return token;
}

std::string TextReader::readCompactString()
{
    constexpr std::size_t chunkSize = 65536;
    auto const length = static_cast<std::size_t>(read<std::uint64_t>());
    if (length == 0)
        return {};

    auto* const buf = mStream.get().rdbuf();
    using Traits = std::istream::traits_type;
    int const sep = buf->sbumpc();
    if (sep == Traits::eof() || static_cast<char>(sep) != ' ')
        throwTextException("Expected space separator before compact string payload.");

    std::string value;
    value.reserve(std::min(length, chunkSize));
    std::size_t totalRead = 0;
    while (totalRead < length)
    {
        auto const toRead = std::min(length - totalRead, chunkSize);
        auto const oldSize = value.size();
        value.resize(oldSize + toRead);
        auto const readSize = static_cast<std::size_t>(buf->sgetn(value.data() + oldSize, static_cast<std::streamsize>(toRead)));
        totalRead += readSize;
        if (readSize != toRead)
            throwTextException("Error reading string from text stream. Attempted to read {} bytes, but only {} bytes were read.", length, totalRead);
    }
    return value;
}

std::string TextReader::readScalarToken()
{
    if (mFormat == TextFormat::Compact)
        return readCompactToken();

    ensureItemPrepared();
    if (mPreparedValue.has_value())
    {
        auto prepared = std::move(*mPreparedValue);
        mPreparedValue.reset();
        if (!prepared)
            throwTextException("Expected scalar value, but encountered nested block.");
        return *prepared;
    }

    // Root scalar
    auto line = takeLine();
    if (!line)
        throwTextException("Unexpected end of text stream while reading scalar value.");
    if (line->isBranch || line->depth != 0)
        throwTextException("Expected root scalar value, but encountered '{}'.", line->content);
    return std::move(line->content);
}

namespace
{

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
        throwTextException("Unable to convert '{}' to floating point representation.", token);
    return value;
#else
    if (token.empty() || isAsciiWhitespace(token.front()))
        throwTextException("Unable to convert '{}' to floating point representation.", token);
    errno = 0;
    char* endPtr = nullptr;
    Float value{};
    if constexpr (std::same_as<Float, float>)
        value = std::strtof(token.c_str(), &endPtr);
    else
        value = std::strtod(token.c_str(), &endPtr);
    if (errno == ERANGE || endPtr != token.c_str() + token.size())
        throwTextException("Unable to convert '{}' to floating point representation.", token);
    return value;
#endif
}

} // namespace

float TextReader::readFloat()
{
    return parseFloatingPointToken<float>(readScalarToken());
}

double TextReader::readDouble()
{
    return parseFloatingPointToken<double>(readScalarToken());
}

std::string TextReader::readString()
{
    if (mFormat == TextFormat::Compact)
        return readCompactString();

    auto const token = readScalarToken();
    return parseFullQuotedString(token);
}

std::vector<std::byte> TextReader::readBytes()
{
    auto const encoded = readString();
    try
    {
        return decodeBinary(encoded, mBinaryEncoding);
    }
    catch (std::exception const& e)
    {
        throwTextException("Failed to decode binary string: {}", e.what());
    }
}

void TextReader::beginComposite()
{
    if (mFormat == TextFormat::Compact)
        return;

    ensureItemPrepared();
    if (mPreparedValue.has_value())
    {
        auto prepared = std::move(*mPreparedValue);
        mPreparedValue.reset();
        if (prepared)
        {
            if (*prepared == "{}")
            {
                mFrames.push_back(Frame{Frame::Kind::Composite, expectedDepth(), true});
                return;
            }
            throwTextException("Expected composite, but encountered '{}'.", *prepared);
        }
        mFrames.push_back(Frame{Frame::Kind::Composite, expectedDepth(), false});
        return;
    }

    // Root composite
    auto const& next = peekLine();
    if (!next)
        throwTextException("Unexpected end of stream while expecting composite.");

    if (!next->isBranch && next->depth == 0 && next->content == "{}")
    {
        [[maybe_unused]] auto consumed = takeLine();
        mFrames.push_back(Frame{Frame::Kind::Composite, 0, true});
        return;
    }

    if (mFormat == TextFormat::Tree)
    {
        if (!next->isBranch)
            throwTextException("Expected tree composite, but encountered '{}'.", next->content);
    }
    else if (next->depth != 0 || next->isBranch || !hasValidCompositeKey(next->content))
    {
        throwTextException("Expected indented composite, but encountered '{}'.", next->content);
    }

    mFrames.push_back(Frame{Frame::Kind::Composite, 0, false});
}

void TextReader::endComposite()
{
    if (mFormat == TextFormat::Compact)
        return;

    if (std::uncaught_exceptions() > 0)
    {
        while (!mFrames.empty() && mFrames.back().kind != Frame::Kind::Composite)
            mFrames.pop_back();
        if (!mFrames.empty())
            mFrames.pop_back();
        mPreparedValue.reset();
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwTextException("endComposite() called without a matching beginComposite().");
    mFrames.pop_back();
}

void TextReader::beginValue(std::string_view const key)
{
    if (mFormat == TextFormat::Compact)
        return;

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwTextException("beginValue() called outside of a composite.");

    auto const& frame = mFrames.back();
    if (frame.isEmpty)
        throwTextException("Cannot read key '{}' from an empty composite.", key);

    auto line = takeLine();
    if (!line)
        throwTextException("Unexpected end of stream while expecting key '{}'.", key);
    if (line->depth != frame.depth)
        throwTextException("Depth mismatch while expecting key '{}': expected depth {}, got {}.", key, frame.depth, line->depth);
    if (mFormat == TextFormat::Tree && !line->isBranch)
        throwTextException("Expected tree branch for key '{}'.", key);

    std::string parsedKey;
    std::size_t colonPos = 0;
    if (!line->content.empty() && line->content.front() == '"')
    {
        parsedKey = parseQuotedString(line->content, colonPos);
        // Exact == check (invariant: colonPos <= line->content.size()) avoids equivalent Mull > boundary mutants.
        if (colonPos == line->content.size() || line->content[colonPos] != ':')
            throwTextException("Expected ':' after quoted key in '{}'.", line->content);
    }
    else
    {
        colonPos = line->content.find(':');
        if (colonPos == std::string::npos)
            throwTextException("Expected ':' after key in '{}'.", line->content);
        parsedKey = line->content.substr(0, colonPos);
    }

    if (parsedKey != key)
        throwTextException("Expected key '{}' does not match actual key '{}'.", key, parsedKey);

    std::string_view const remainder = std::string_view(line->content).substr(colonPos + 1);
    if (remainder.empty())
    {
        mPreparedValue = std::optional<std::string>{std::nullopt};
    }
    else if (remainder.front() == ' ')
    {
        mPreparedValue = std::optional<std::string>{std::string(remainder.substr(1))};
    }
    else
    {
        throwTextException("Expected space or end of line after ':' for key '{}'.", key);
    }
}

void TextReader::endValue() {}

std::optional<std::size_t> TextReader::beginSequence()
{
    if (mFormat == TextFormat::Compact)
        return static_cast<std::size_t>(read<std::uint64_t>());

    ensureItemPrepared();
    if (mPreparedValue.has_value())
    {
        auto prepared = std::move(*mPreparedValue);
        mPreparedValue.reset();
        if (prepared)
        {
            if (*prepared == "[]")
            {
                mFrames.push_back(Frame{Frame::Kind::Sequence, expectedDepth(), true});
                return std::nullopt;
            }
            throwTextException("Expected sequence, but encountered '{}'.", *prepared);
        }
        mFrames.push_back(Frame{Frame::Kind::Sequence, expectedDepth(), false});
        return std::nullopt;
    }

    // Root sequence
    auto const& next = peekLine();
    if (!next)
        throwTextException("Unexpected end of stream while expecting sequence.");

    if (!next->isBranch && next->depth == 0 && next->content == "[]")
    {
        [[maybe_unused]] auto consumed = takeLine();
        mFrames.push_back(Frame{Frame::Kind::Sequence, 0, true});
        return std::nullopt;
    }

    if (!next->isBranch || next->depth != 0)
        throwTextException("Expected sequence item, but encountered '{}'.", next->content);

    mFrames.push_back(Frame{Frame::Kind::Sequence, 0, false});
    return std::nullopt;
}

void TextReader::endSequence()
{
    if (mFormat == TextFormat::Compact)
        return;

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
        throwTextException("endSequence() called without a matching beginSequence().");

    if (!isAtEndSequence())
        throwTextException("Expected end of sequence, but additional elements remain.");

    mFrames.pop_back();
}

bool TextReader::beginNullable()
{
    if (mFormat == TextFormat::Compact)
        return read<bool>();

    constexpr std::string_view kSomePrefix = "some(";

    ensureItemPrepared();
    if (mPreparedValue.has_value())
    {
        if (*mPreparedValue)
        {
            auto const& token = **mPreparedValue;
            if (token == "null")
            {
                mPreparedValue.reset();
                return true;
            }
            if (token.starts_with(kSomePrefix) && token.ends_with(')'))
            {
                *mPreparedValue = token.substr(kSomePrefix.size(), token.size() - kSomePrefix.size() - 1);
                return false;
            }
        }
        return false;
    }

    // Root nullable
    auto const& next = peekLine();
    if (next && !next->isBranch && next->depth == 0)
    {
        if (next->content == "null")
        {
            [[maybe_unused]] auto consumed = takeLine();
            return true;
        }
        if (next->content.starts_with(kSomePrefix) && next->content.ends_with(')'))
        {
            auto consumed = takeLine();
            mPreparedValue = std::optional<std::string>{consumed->content.substr(kSomePrefix.size(), consumed->content.size() - kSomePrefix.size() - 1)};
            return false;
        }
    }
    return false;
}

void TextReader::endNullable() {}

} // namespace morpheus::serialisation
