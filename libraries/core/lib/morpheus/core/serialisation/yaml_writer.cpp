#include "morpheus/core/serialisation/yaml_writer.hpp"

#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"

#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <string_view>

namespace morpheus::serialisation
{

namespace
{

constexpr std::string_view kIndentUnit = "  ";

[[nodiscard]] std::string escapeDoubleQuoted(std::string_view const value)
{
    std::string out;
    out.push_back('"');
    for (char const ch : value)
    {
        auto const uch = static_cast<unsigned char>(ch);
        switch (ch)
        {
        case '"':
            out.append(R"(\")");
            break;
        case '\\':
            out.append(R"(\\)");
            break;
        case '\n':
            out.append(R"(\n)");
            break;
        case '\r':
            out.append(R"(\r)");
            break;
        case '\t':
            out.append(R"(\t)");
            break;
        case '\0':
            out.append(R"(\0)");
            break;
        default:
            if (uch < 0x20U || uch == 0x7FU)
                out.append(conf::fmt::format("\\x{:02X}", static_cast<unsigned>(uch)));
            else
                out.push_back(ch);
            break;
        }
    }
    out.push_back('"');
    return out;
}

[[nodiscard]] bool isYamlCoreKeyword(std::string_view const token) noexcept
{
    return token == "null" || token == "Null" || token == "NULL" || token == "~" || token == "true" || token == "True" || token == "TRUE" || token == "false" ||
           token == "False" || token == "FALSE";
}

[[nodiscard]] bool keyNeedsQuoting(std::string_view const key) noexcept
{
    if (key.empty() || isYamlCoreKeyword(key))
        return true;

    char const first = key.front();
    bool const validFirst = (first >= 'A' && first <= 'Z') || (first >= 'a' && first <= 'z') || first == '_';
    if (!validFirst)
        return true;

    for (char const ch : key)
    {
        bool const validChar = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.';
        if (!validChar)
            return true;
    }
    return false;
}

[[nodiscard]] std::string formatKey(std::string_view const key)
{
    if (keyNeedsQuoting(key))
        return escapeDoubleQuoted(key);
    return std::string(key);
}

template <std::floating_point Float>
[[nodiscard]] std::string formatFloat(Float const value)
{
    if (std::isnan(value))
        return ".nan";
    // Use std::signbit rather than value > 0: infinities are never zero, so > vs >= is an equivalent Mull mutant.
    if (std::isinf(value))
        return std::signbit(value) ? "-.inf" : ".inf";
    if (value == Float{0})
        return std::signbit(value) ? "-0.0" : "0";
    return conf::fmt::format("{}", value);
}

} // namespace

YamlWriter::YamlWriter(std::ostream& stream, BinaryEncoding const binaryEncoding) noexcept
    : mStream(stream)
    , mBinaryEncoding(binaryEncoding)
    , mInitialUncaughtExceptions(std::uncaught_exceptions())
{}

void YamlWriter::writeRaw(std::string_view const text)
{
    auto const written = static_cast<std::size_t>(mStream.rdbuf()->sputn(text.data(), static_cast<std::streamsize>(text.size())));
    if (written != text.size())
        throwYamlException("Error writing data to YAML stream. Attempted to write {} bytes, but only {} bytes were written.", text.size(), written);
}

void YamlWriter::writeRawChar(char const c)
{
    if (mStream.rdbuf()->sputc(c) == std::ostream::traits_type::eof())
        throwYamlException("Error writing character to YAML stream.");
}

void YamlWriter::writeIndent(std::size_t const depth)
{
    for (std::size_t i = 0; i < depth; ++i)
        writeRaw(kIndentUnit);
}

void YamlWriter::prepareSequenceItem()
{
    if (!mFrames.empty() && mFrames.back().kind == Frame::Kind::Sequence)
    {
        auto& frame = mFrames.back();
        if (!frame.hasChildren)
        {
            frame.hasChildren = true;
            if (mExpectingInlinePrefix)
            {
                writeRawChar('\n');
                mExpectingInlinePrefix = false;
            }
        }
        else
        {
            writeRawChar('\n');
        }
        writeIndent(mFrames.size() - 1);
        writeRawChar('-');
        mExpectingInlinePrefix = true;
    }
}

void YamlWriter::writeScalarToken(std::string_view const token)
{
    mConsecutiveNonNullables = 0;
    prepareSequenceItem();
    if (mExpectingInlinePrefix)
    {
        writeRawChar(' ');
        mExpectingInlinePrefix = false;
    }
    writeRaw(token);
}

void YamlWriter::beginComposite()
{
    mConsecutiveNonNullables = 0;
    prepareSequenceItem();
    mFrames.push_back(Frame{Frame::Kind::Composite, false});
}

void YamlWriter::endComposite()
{
    if (std::uncaught_exceptions() > mInitialUncaughtExceptions)
    {
        while (!mFrames.empty() && mFrames.back().kind != Frame::Kind::Composite)
            mFrames.pop_back();
        if (!mFrames.empty())
            mFrames.pop_back();
        mExpectingInlinePrefix = false;
        mConsecutiveNonNullables = 0;
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwYamlException("endComposite() called without a matching beginComposite().");

    bool const wasEmpty = !mFrames.back().hasChildren;
    mFrames.pop_back();
    if (wasEmpty)
    {
        if (mExpectingInlinePrefix)
        {
            writeRawChar(' ');
            mExpectingInlinePrefix = false;
        }
        writeRaw("{}");
    }
}

void YamlWriter::beginValue(std::string_view const key)
{
    mConsecutiveNonNullables = 0;
    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwYamlException("beginValue() called outside of a composite.");

    auto& frame = mFrames.back();
    if (!frame.hasChildren)
    {
        frame.hasChildren = true;
        if (mExpectingInlinePrefix)
        {
            writeRawChar('\n');
            mExpectingInlinePrefix = false;
        }
    }
    else
    {
        writeRawChar('\n');
    }
    writeIndent(mFrames.size() - 1);
    writeRaw(formatKey(key));
    writeRawChar(':');
    mExpectingInlinePrefix = true;
}

void YamlWriter::endValue() {}

void YamlWriter::beginSequence(std::optional<std::size_t> const /*size*/)
{
    mConsecutiveNonNullables = 0;
    prepareSequenceItem();
    mFrames.push_back(Frame{Frame::Kind::Sequence, false});
}

void YamlWriter::endSequence()
{
    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
        throwYamlException("endSequence() called without a matching beginSequence().");

    bool const wasEmpty = !mFrames.back().hasChildren;
    mFrames.pop_back();
    if (wasEmpty)
    {
        if (mExpectingInlinePrefix)
        {
            writeRawChar(' ');
            mExpectingInlinePrefix = false;
        }
        writeRaw("[]");
    }
}

void YamlWriter::beginNullable(bool const null)
{
    if (null)
    {
        if (mConsecutiveNonNullables == 0)
            writeScalarToken("null");
        else
            writeScalarToken(conf::fmt::format("!some:{} null", mConsecutiveNonNullables));
    }
    else
    {
        ++mConsecutiveNonNullables;
    }
}

void YamlWriter::endNullable()
{
    mConsecutiveNonNullables = 0;
}

void YamlWriter::write(bool const value)
{
    writeScalarToken(value ? "true" : "false");
}

void YamlWriter::write(std::byte const value)
{
    write(static_cast<std::uint8_t>(value));
}

void YamlWriter::write(std::uint8_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void YamlWriter::write(std::int8_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void YamlWriter::write(std::uint16_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void YamlWriter::write(std::int16_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void YamlWriter::write(std::uint32_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void YamlWriter::write(std::int32_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void YamlWriter::write(std::uint64_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void YamlWriter::write(std::int64_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void YamlWriter::write(float const value)
{
    writeScalarToken(formatFloat(value));
}

void YamlWriter::write(double const value)
{
    writeScalarToken(formatFloat(value));
}

void YamlWriter::write(long double const value)
{
    writeScalarToken(formatFloat(value));
}

void YamlWriter::write(std::string_view const value)
{
    writeScalarToken(escapeDoubleQuoted(value));
}

void YamlWriter::write(std::span<std::byte const> const value)
{
    write(std::string_view(encodeBinary(value, mBinaryEncoding)));
}

} // namespace morpheus::serialisation
