#include "morpheus/core/serialisation/text_writer.hpp"

#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace morpheus::serialisation
{

namespace
{

constexpr std::string_view kIndentUnit = "  ";
constexpr std::string_view kTreeBranch = "├─";
constexpr std::string_view kTreeLastBranch = "└─";
constexpr std::string_view kTreeVertical = "│  ";
constexpr std::string_view kTreeSpace = "   ";

[[nodiscard]] std::string escapeQuotedString(std::string_view const value)
{
    std::string out;
    out.reserve(value.size() + 2);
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
        if (uch <= 0x20U || uch >= 0x7FU || ch == ':' || ch == '"' || ch == '\\')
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

TextWriter::TextWriter(std::ostream& stream, TextFormat const format, BinaryEncoding const binaryEncoding) noexcept
    : mStream(stream)
    , mFormat(format)
    , mBinaryEncoding(binaryEncoding)
{}

void TextWriter::writeRaw(std::string_view const text)
{
    if (text.empty())
        return;

    auto const written = static_cast<std::size_t>(mStream.rdbuf()->sputn(text.data(), static_cast<std::streamsize>(text.size())));
    if (written != text.size())
        throwTextException("Error writing data to text stream. Attempted to write {} bytes, but only {} bytes were written.", text.size(), written);
}

void TextWriter::writeRawChar(char const c)
{
    if (mStream.rdbuf()->sputc(c) == std::ostream::traits_type::eof())
        throwTextException("Error writing character to text stream.");
}

void TextWriter::writeIndent(std::size_t const depth)
{
    for (std::size_t i = 0; i < depth; ++i)
        writeRaw(kIndentUnit);
}

void TextWriter::writeCompactToken(std::string_view const token)
{
    if (mCompactHasWritten)
        writeRawChar(' ');
    mCompactHasWritten = true;
    writeRaw(token);
}

void TextWriter::prepareIndentedSequenceItem()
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

void TextWriter::attachTreeNode(TreeNode node)
{
    if (mTreeStack.empty())
    {
        renderTreeNode(node);
        return;
    }

    auto& parent = mTreeStack.back();
    if (parent.kind == TreeNode::Kind::Composite)
    {
        if (mPendingKeys.empty())
            throwTextException("Composite field written without a preceding beginValue(key).");
        node.key = std::move(mPendingKeys.back());
        mPendingKeys.pop_back();
    }
    parent.children.push_back(std::move(node));
}

void TextWriter::renderTreeNode(TreeNode const& node)
{
    switch (node.kind)
    {
    case TreeNode::Kind::Scalar:
        writeRaw(node.value);
        break;
    case TreeNode::Kind::Composite:
        if (node.children.empty())
            writeRaw("{}");
        else
            renderTreeChildren(node.children, true, "", false);
        break;
    case TreeNode::Kind::Sequence:
        if (node.children.empty())
            writeRaw("[]");
        else
            renderTreeChildren(node.children, false, "", false);
        break;
    }
}

void TextWriter::renderTreeChildren(std::vector<TreeNode> const& children, bool const isComposite, std::string const& prefix, bool const leadingNewline)
{
    for (std::size_t i = 0; i < children.size(); ++i)
    {
        bool const isLast = (i + 1 == children.size());
        if (leadingNewline || i > 0)
            writeRawChar('\n');

        writeRaw(prefix);
        writeRaw(isLast ? kTreeLastBranch : kTreeBranch);

        auto const& child = children[i];
        std::string const childPrefix = prefix + std::string(isLast ? kTreeSpace : kTreeVertical);

        if (isComposite)
        {
            writeRawChar(' ');
            writeRaw(formatKey(child.key));
            writeRawChar(':');
        }

        switch (child.kind)
        {
        case TreeNode::Kind::Scalar:
            writeRawChar(' ');
            writeRaw(child.value);
            break;
        case TreeNode::Kind::Composite:
            if (child.children.empty())
                writeRaw(" {}");
            else
                renderTreeChildren(child.children, true, childPrefix, true);
            break;
        case TreeNode::Kind::Sequence:
            if (child.children.empty())
                writeRaw(" []");
            else
                renderTreeChildren(child.children, false, childPrefix, true);
            break;
        }
    }
}

void TextWriter::writeScalarToken(std::string_view const token)
{
    mConsecutiveNonNullables = 0;
    switch (mFormat)
    {
    case TextFormat::Compact:
        writeCompactToken(token);
        break;
    case TextFormat::Indented:
        prepareIndentedSequenceItem();
        if (mExpectingInlinePrefix)
        {
            writeRawChar(' ');
            mExpectingInlinePrefix = false;
        }
        writeRaw(token);
        break;
    case TextFormat::Tree:
    {
        TreeNode node;
        node.kind = TreeNode::Kind::Scalar;
        node.value = std::string(token);
        attachTreeNode(std::move(node));
        break;
    }
    }
}

void TextWriter::beginComposite()
{
    mConsecutiveNonNullables = 0;
    switch (mFormat)
    {
    case TextFormat::Compact:
        break;
    case TextFormat::Indented:
        prepareIndentedSequenceItem();
        mFrames.push_back(Frame{Frame::Kind::Composite, false});
        break;
    case TextFormat::Tree:
    {
        TreeNode node;
        node.kind = TreeNode::Kind::Composite;
        mTreeStack.push_back(std::move(node));
        break;
    }
    }
}

void TextWriter::endComposite()
{
    switch (mFormat)
    {
    case TextFormat::Compact:
        break;
    case TextFormat::Indented:
    {
        if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
            throwTextException("endComposite() called without a matching beginComposite().");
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
        break;
    }
    case TextFormat::Tree:
    {
        if (mTreeStack.empty() || mTreeStack.back().kind != TreeNode::Kind::Composite)
            throwTextException("endComposite() called without a matching beginComposite().");
        auto node = std::move(mTreeStack.back());
        mTreeStack.pop_back();
        attachTreeNode(std::move(node));
        break;
    }
    }
}

void TextWriter::beginValue(std::string_view const key)
{
    mConsecutiveNonNullables = 0;
    switch (mFormat)
    {
    case TextFormat::Compact:
        break;
    case TextFormat::Indented:
    {
        if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
            throwTextException("beginValue() called outside of a composite.");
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
        break;
    }
    case TextFormat::Tree:
        if (mTreeStack.empty() || mTreeStack.back().kind != TreeNode::Kind::Composite)
            throwTextException("beginValue() called outside of a composite.");
        mPendingKeys.emplace_back(key);
        break;
    }
}

void TextWriter::endValue() {}

void TextWriter::beginSequence(std::optional<std::size_t> const size)
{
    mConsecutiveNonNullables = 0;
    switch (mFormat)
    {
    case TextFormat::Compact:
        if (!size)
            throwTextException("Sequence does not provide size. This must be provided for compact text serialisation.");
        write(static_cast<std::uint64_t>(*size));
        break;
    case TextFormat::Indented:
        prepareIndentedSequenceItem();
        mFrames.push_back(Frame{Frame::Kind::Sequence, false});
        break;
    case TextFormat::Tree:
    {
        TreeNode node;
        node.kind = TreeNode::Kind::Sequence;
        mTreeStack.push_back(std::move(node));
        break;
    }
    }
}

void TextWriter::endSequence()
{
    switch (mFormat)
    {
    case TextFormat::Compact:
        break;
    case TextFormat::Indented:
    {
        if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
            throwTextException("endSequence() called without a matching beginSequence().");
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
        break;
    }
    case TextFormat::Tree:
    {
        if (mTreeStack.empty() || mTreeStack.back().kind != TreeNode::Kind::Sequence)
            throwTextException("endSequence() called without a matching beginSequence().");
        auto node = std::move(mTreeStack.back());
        mTreeStack.pop_back();
        attachTreeNode(std::move(node));
        break;
    }
    }
}

void TextWriter::beginNullable(bool const null)
{
    switch (mFormat)
    {
    case TextFormat::Compact:
        write(null);
        break;
    case TextFormat::Indented:
    case TextFormat::Tree:
        if (null)
        {
            if (mConsecutiveNonNullables == 0)
            {
                writeScalarToken("null");
            }
            else
            {
                // Omit reserve() size arithmetic so capacity-only hints do not create equivalent Mull mutants.
                std::string token;
                for (std::size_t i = 0; i < mConsecutiveNonNullables; ++i)
                    token.append("some(");
                token.append("null");
                token.append(mConsecutiveNonNullables, ')');
                writeScalarToken(token);
            }
        }
        else
        {
            ++mConsecutiveNonNullables;
        }
        break;
    }
}

void TextWriter::endNullable()
{
    mConsecutiveNonNullables = 0;
}

void TextWriter::write(bool const value)
{
    writeScalarToken(value ? "true" : "false");
}

void TextWriter::write(std::byte const value)
{
    write(static_cast<std::uint8_t>(value));
}

void TextWriter::write(std::uint8_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void TextWriter::write(std::int8_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void TextWriter::write(std::uint16_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void TextWriter::write(std::int16_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void TextWriter::write(std::uint32_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void TextWriter::write(std::int32_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void TextWriter::write(std::uint64_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void TextWriter::write(std::int64_t const value)
{
    writeScalarToken(conf::fmt::format("{}", value));
}

void TextWriter::write(float const value)
{
    writeScalarToken(formatFloat(value));
}

void TextWriter::write(double const value)
{
    writeScalarToken(formatFloat(value));
}

void TextWriter::write(std::string_view const value)
{
    if (mFormat == TextFormat::Compact)
    {
        writeCompactToken(conf::fmt::format("{}", value.size()));
        if (!value.empty())
        {
            writeRawChar(' ');
            writeRaw(value);
        }
    }
    else
    {
        writeScalarToken(escapeQuotedString(value));
    }
}

void TextWriter::write(std::span<std::byte const> const value)
{
    write(std::string_view(encodeBinary(value, mBinaryEncoding)));
}

} // namespace morpheus::serialisation
