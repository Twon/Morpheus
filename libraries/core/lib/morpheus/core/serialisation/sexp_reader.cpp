#include "morpheus/core/serialisation/sexp_reader.hpp"

#include <cerrno>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <istream>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morpheus::serialisation
{

struct SexpReader::Node
{
    enum class Kind : std::uint8_t
    {
        Atom,
        String,
        List
    };

    Kind kind = Kind::Atom;
    std::string text;
    std::vector<Node> elements;
};

namespace
{

constexpr std::size_t kMaxNestingDepth = 256;

[[nodiscard]] constexpr bool isAsciiWhitespace(char const ch) noexcept
{
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

[[nodiscard]] constexpr bool isDelimiter(char const ch) noexcept
{
    return isAsciiWhitespace(ch) || ch == '(' || ch == ')' || ch == '"';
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
        throwSexpException("Unable to convert '{}' to floating point representation.", token);
    return value;
#else
    errno = 0;
    char* endPtr = nullptr;
    Float value{};
    if constexpr (std::same_as<Float, float>)
        value = std::strtof(token.c_str(), &endPtr);
    else if constexpr (std::same_as<Float, double>)
        value = std::strtod(token.c_str(), &endPtr);
    else
        value = std::strtold(token.c_str(), &endPtr);
    if (errno == ERANGE || endPtr != token.c_str() + token.size())
        throwSexpException("Unable to convert '{}' to floating point representation.", token);
    return value;
#endif
}

} // namespace

SexpReader::SexpReader(std::istream& stream, BinaryEncoding const binaryEncoding) noexcept
    : mStream(stream)
    , mBinaryEncoding(binaryEncoding)
{}

SexpReader::SexpReader(SexpReader&&) noexcept = default;
SexpReader& SexpReader::operator=(SexpReader&&) noexcept = default;
SexpReader::~SexpReader() = default;

int SexpReader::peekChar()
{
    auto const ch = mStream.get().peek();
    if (mStream.get().bad())
        throwSexpException("Error reading from sexp stream.");
    return ch;
}

int SexpReader::getChar()
{
    auto const ch = mStream.get().get();
    if (mStream.get().bad())
        throwSexpException("Error reading from sexp stream.");
    return ch;
}

void SexpReader::skipWhitespace()
{
    using Traits = std::istream::traits_type;
    int ch = peekChar();
    while (ch != Traits::eof() && isAsciiWhitespace(static_cast<char>(ch)))
    {
        (void)getChar();
        ch = peekChar();
    }
}

std::string SexpReader::parseAtom()
{
    using Traits = std::istream::traits_type;
    std::string token;
    int ch = peekChar();
    while (ch != Traits::eof() && !isDelimiter(static_cast<char>(ch)))
    {
        token.push_back(static_cast<char>(getChar()));
        ch = peekChar();
    }
    return token;
}

std::string SexpReader::parseQuotedString()
{
    using Traits = std::istream::traits_type;
    (void)getChar(); // consume opening '"'

    std::string out;
    while (true)
    {
        int const ch = getChar();
        if (ch == Traits::eof())
            throwSexpException("Unterminated quoted string in sexp stream.");

        char const c = static_cast<char>(ch);
        if (c == '"')
            return out;

        if (c == '\\')
        {
            int const esc = getChar();
            if (esc == Traits::eof())
                throwSexpException("Unterminated escape sequence in sexp string.");

            switch (static_cast<char>(esc))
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
                int const hiCh = getChar();
                int const loCh = getChar();
                if (hiCh == Traits::eof() || loCh == Traits::eof())
                    throwSexpException("Truncated hex escape sequence in sexp string.");
                int const hi = parseHexDigit(static_cast<char>(hiCh));
                int const lo = parseHexDigit(static_cast<char>(loCh));
                if (hi < 0 || lo < 0)
                    throwSexpException("Invalid hex escape sequence in sexp string.");
                out.push_back(static_cast<char>((static_cast<unsigned>(hi) << 4U) | static_cast<unsigned>(lo)));
                break;
            }
            default:
                throwSexpException("Unknown escape sequence '\\{}' in sexp string.", static_cast<char>(esc));
            }
        }
        else
        {
            out.push_back(c);
        }
    }
}

SexpReader::Node SexpReader::parseNode(std::size_t const depth)
{
    using Traits = std::istream::traits_type;
    skipWhitespace();
    int const ch = peekChar();
    if (ch == Traits::eof())
        throwSexpException("Unexpected end of sexp stream.");

    char const c = static_cast<char>(ch);
    if (c == '"')
        return Node{Node::Kind::String, parseQuotedString(), {}};

    if (c == ')')
        throwSexpException("Unexpected ')' in sexp stream.");

    if (c == '(')
    {
        if (depth == kMaxNestingDepth)
            throwSexpException("Maximum sexp nesting depth ({}) exceeded.", kMaxNestingDepth);
        (void)getChar();
        Node list{Node::Kind::List, {}, {}};
        while (true)
        {
            skipWhitespace();
            int const next = peekChar();
            if (next == Traits::eof())
                throwSexpException("Unterminated list in sexp stream.");
            if (static_cast<char>(next) == ')')
            {
                (void)getChar();
                return list;
            }
            list.elements.push_back(parseNode(depth + 1));
        }
    }

    return Node{Node::Kind::Atom, parseAtom(), {}};
}

SexpReader::Node const& SexpReader::acquireCurrentNode()
{
    if (mCurrent != nullptr)
        return *mCurrent;

    if (!mFrames.empty())
    {
        auto& frame = mFrames.back();
        if (frame.kind == Frame::Kind::Sequence)
        {
            if (frame.index == frame.node->elements.size())
                throwSexpException("Attempted to read past end of sequence.");
            mCurrent = &frame.node->elements[frame.index++];
            return *mCurrent;
        }
        throwSexpException("Attempted to read value inside composite without beginValue().");
    }

    mRoot = std::make_unique<Node>(parseNode());
    mCurrent = mRoot.get();
    return *mCurrent;
}

SexpReader::Node const& SexpReader::consumeCurrentNode()
{
    auto const& node = acquireCurrentNode();
    mCurrent = nullptr;
    return node;
}

std::string SexpReader::readAtomToken()
{
    auto const& node = consumeCurrentNode();
    if (node.kind != Node::Kind::Atom)
        throwSexpException("Expected atom token in sexp stream.");
    return node.text;
}

float SexpReader::readFloat()
{
    return parseFloatingPointToken<float>(readAtomToken());
}

double SexpReader::readDouble()
{
    return parseFloatingPointToken<double>(readAtomToken());
}

long double SexpReader::readLongDouble()
{
    return parseFloatingPointToken<long double>(readAtomToken());
}

std::string SexpReader::readString()
{
    auto const& node = consumeCurrentNode();
    if (node.kind != Node::Kind::String)
        throwSexpException("Expected quoted string in sexp stream.");
    return node.text;
}

std::vector<std::byte> SexpReader::readBytes()
{
    auto const encoded = readString();
    try
    {
        return decodeBinary(encoded, mBinaryEncoding);
    }
    catch (std::exception const& e)
    {
        throwSexpException("Failed to decode binary string: {}", e.what());
    }
}

bool SexpReader::isAtEndSequence() const noexcept
{
    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
        return true;

    auto const& frame = mFrames.back();
    return frame.index == frame.node->elements.size();
}

void SexpReader::beginComposite()
{
    auto const& node = consumeCurrentNode();
    if (node.kind != Node::Kind::List)
        throwSexpException("Expected composite list in sexp stream.");
    mFrames.push_back(Frame{Frame::Kind::Composite, &node, 0});
}

void SexpReader::endComposite()
{
    if (std::uncaught_exceptions() > 0)
    {
        while (!mFrames.empty() && mFrames.back().kind != Frame::Kind::Composite)
            mFrames.pop_back();
        if (!mFrames.empty())
            mFrames.pop_back();
        mCurrent = nullptr;
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwSexpException("endComposite() called without a matching beginComposite().");
    mFrames.pop_back();
}

void SexpReader::beginValue(std::string_view const key)
{
    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwSexpException("beginValue() called outside of a composite.");

    auto& frame = mFrames.back();
    if (frame.index == frame.node->elements.size())
        throwSexpException("Missing key '{}' in composite.", key);

    auto const& entry = frame.node->elements[frame.index++];
    if (entry.kind != Node::Kind::List || entry.elements.size() != 2)
        throwSexpException("Expected (key value) pair for key '{}' in composite.", key);

    auto const& keyNode = entry.elements[0];
    if (keyNode.kind == Node::Kind::List)
        throwSexpException("Expected scalar key for '{}' in composite.", key);

    if (keyNode.text != key)
        throwSexpException("Expected key '{}' does not match actual key '{}'.", key, keyNode.text);

    mCurrent = &entry.elements[1];
}

void SexpReader::endValue()
{
    mCurrent = nullptr;
}

std::optional<std::size_t> SexpReader::beginSequence()
{
    auto const& node = consumeCurrentNode();
    if (node.kind != Node::Kind::List)
        throwSexpException("Expected sequence list in sexp stream.");
    mFrames.push_back(Frame{Frame::Kind::Sequence, &node, 0});
    return std::nullopt;
}

void SexpReader::endSequence()
{
    if (std::uncaught_exceptions() > 0)
    {
        if (!mFrames.empty() && mFrames.back().kind == Frame::Kind::Sequence)
            mFrames.pop_back();
        mCurrent = nullptr;
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
        throwSexpException("endSequence() called without a matching beginSequence().");

    if (!isAtEndSequence())
        throwSexpException("Expected end of sequence, but additional elements remain.");

    mFrames.pop_back();
}

bool SexpReader::beginNullable()
{
    auto const& node = acquireCurrentNode();
    if (node.kind == Node::Kind::Atom && node.text == "nil")
    {
        mCurrent = nullptr;
        return true;
    }

    if (node.kind == Node::Kind::List && node.elements.size() == 2 && node.elements[0].kind == Node::Kind::Atom && node.elements[0].text == "some")
    {
        mCurrent = &node.elements[1];
        return false;
    }

    return false;
}

void SexpReader::endNullable() {}

} // namespace morpheus::serialisation
