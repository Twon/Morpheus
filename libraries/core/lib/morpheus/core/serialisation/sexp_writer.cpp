#include "morpheus/core/serialisation/sexp_writer.hpp"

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

[[nodiscard]] std::string escapeQuotedString(std::string_view const value)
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

[[nodiscard]] bool keyNeedsQuoting(std::string_view const key) noexcept
{
    if (key.empty())
        return true;

    for (char const ch : key)
    {
        auto const uch = static_cast<unsigned char>(ch);
        if (uch <= 0x20U || uch >= 0x7FU || ch == '(' || ch == ')' || ch == '"' || ch == '\\')
            return true;
    }
    return false;
}

[[nodiscard]] std::string formatKey(std::string_view const key)
{
    if (keyNeedsQuoting(key))
        return escapeQuotedString(key);
    return std::string(key);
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

SexpWriter::SexpWriter(std::ostream& stream, BinaryEncoding const binaryEncoding) noexcept
    : mStream(stream)
    , mBinaryEncoding(binaryEncoding)
{}

void SexpWriter::writeRaw(std::string_view const text)
{
    auto const written = static_cast<std::size_t>(mStream.rdbuf()->sputn(text.data(), static_cast<std::streamsize>(text.size())));
    if (written != text.size())
        throwSexpException("Error writing data to sexp stream. Attempted to write {} bytes, but only {} bytes were written.", text.size(), written);
}

void SexpWriter::writeRawChar(char const c)
{
    if (mStream.rdbuf()->sputc(c) == std::ostream::traits_type::eof())
        throwSexpException("Error writing character to sexp stream.");
}

void SexpWriter::prepareItem()
{
    if (!mFrames.empty() && mFrames.back().kind == Frame::Kind::Sequence)
    {
        auto& frame = mFrames.back();
        if (frame.hasItems)
            writeRawChar(' ');
        else
            frame.hasItems = true;
    }
}

void SexpWriter::writeScalarToken(std::string_view const token)
{
    mConsecutiveNonNullables = 0;
    prepareItem();
    writeRaw(token);
}

void SexpWriter::beginComposite()
{
    mConsecutiveNonNullables = 0;
    prepareItem();
    writeRawChar('(');
    mFrames.push_back(Frame{Frame::Kind::Composite, false, std::uncaught_exceptions()});
}

void SexpWriter::endComposite()
{
    auto const uncaught = std::uncaught_exceptions();
    if (!mFrames.empty() && uncaught > mFrames.back().uncaughtExceptions)
    {
        while (!mFrames.empty() && mFrames.back().kind != Frame::Kind::Composite)
            mFrames.pop_back();
        if (!mFrames.empty())
            mFrames.pop_back();
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwSexpException("endComposite() called without a matching beginComposite().");
    mFrames.pop_back();
    writeRawChar(')');
}

void SexpWriter::beginValue(std::string_view const key)
{
    mConsecutiveNonNullables = 0;
    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwSexpException("beginValue() called outside of a composite.");

    auto& frame = mFrames.back();
    if (frame.hasItems)
        writeRawChar(' ');
    else
        frame.hasItems = true;

    writeRawChar('(');
    writeRaw(formatKey(key));
    writeRawChar(' ');
    mFrames.push_back(Frame{Frame::Kind::Value, false, std::uncaught_exceptions()});
}

void SexpWriter::endValue()
{
    if (!mFrames.empty() && std::uncaught_exceptions() > mFrames.back().uncaughtExceptions)
    {
        if (mFrames.back().kind == Frame::Kind::Value)
            mFrames.pop_back();
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Value)
        throwSexpException("endValue() called without a matching beginValue().");
    mFrames.pop_back();
    writeRawChar(')');
}

void SexpWriter::beginSequence(std::optional<std::size_t> const /*size*/)
{
    mConsecutiveNonNullables = 0;
    prepareItem();
    writeRawChar('(');
    mFrames.push_back(Frame{Frame::Kind::Sequence, false, std::uncaught_exceptions()});
}

void SexpWriter::endSequence()
{
    if (!mFrames.empty() && std::uncaught_exceptions() > mFrames.back().uncaughtExceptions)
    {
        if (mFrames.back().kind == Frame::Kind::Sequence)
            mFrames.pop_back();
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
        throwSexpException("endSequence() called without a matching beginSequence().");
    mFrames.pop_back();
    writeRawChar(')');
}

void SexpWriter::beginNullable(bool const null)
{
    if (null)
    {
        if (mConsecutiveNonNullables == 0)
        {
            writeScalarToken("nil");
        }
        else
        {
            std::string token;
            for (std::size_t i = 0; i < mConsecutiveNonNullables; ++i)
                token.append("(some ");
            token.append("nil");
            token.append(mConsecutiveNonNullables, ')');
            writeScalarToken(token);
        }
    }
    else
    {
        ++mConsecutiveNonNullables;
    }
}

void SexpWriter::endNullable()
{
    mConsecutiveNonNullables = 0;
}

void SexpWriter::write(bool const value)
{
    writeScalarToken(value ? "true" : "false");
}

void SexpWriter::write(std::byte const value)
{
    write(static_cast<std::uint8_t>(value));
}

void SexpWriter::write(std::uint8_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void SexpWriter::write(std::int8_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void SexpWriter::write(std::uint16_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void SexpWriter::write(std::int16_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void SexpWriter::write(std::uint32_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void SexpWriter::write(std::int32_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void SexpWriter::write(std::uint64_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void SexpWriter::write(std::int64_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void SexpWriter::write(float const value)
{
    writeScalarToken(formatFloat(value));
}

void SexpWriter::write(double const value)
{
    writeScalarToken(formatFloat(value));
}

void SexpWriter::write(long double const value)
{
    writeScalarToken(formatFloat(value));
}

void SexpWriter::write(std::string_view const value)
{
    writeScalarToken(escapeQuotedString(value));
}

void SexpWriter::write(std::span<std::byte const> const value)
{
    write(std::string_view(encodeBinary(value, mBinaryEncoding)));
}

} // namespace morpheus::serialisation
