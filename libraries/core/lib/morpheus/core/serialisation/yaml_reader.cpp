#include "morpheus/core/serialisation/yaml_reader.hpp"

#include <cerrno>
#include <charconv>
#include <cmath>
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
#include <unordered_set>
#include <utility>
#include <vector>

namespace morpheus::serialisation
{

namespace detail
{

struct YamlMappingEntry;

struct YamlNode
{
    enum class Kind : std::uint8_t
    {
        Null,
        Scalar,
        Mapping,
        Sequence
    };

    YamlNode() = default;
    YamlNode(YamlNode const&);
    YamlNode(YamlNode&&) noexcept;
    YamlNode& operator=(YamlNode const&);
    YamlNode& operator=(YamlNode&&) noexcept;
    ~YamlNode();

    Kind kind = Kind::Null;
    bool isQuoted = false;
    std::size_t someDepth = 0;
    std::string scalar;
    std::vector<YamlMappingEntry> mapping;
    std::unordered_set<std::string> mappingKeys;
    std::vector<YamlNode> sequence;
};

struct YamlMappingEntry
{
    std::string first;
    YamlNode second;
};

YamlNode::YamlNode(YamlNode const&) = default;
YamlNode::YamlNode(YamlNode&&) noexcept = default;
YamlNode& YamlNode::operator=(YamlNode const&) = default;
YamlNode& YamlNode::operator=(YamlNode&&) noexcept = default;
YamlNode::~YamlNode() = default;

} // namespace detail

namespace
{

struct YamlLine
{
    std::size_t indent = 0;
    std::string text;
};

[[nodiscard]] constexpr bool isSpaceOrTab(char const ch) noexcept
{
    return ch == ' ' || ch == '\t';
}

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

[[nodiscard]] std::string_view trimView(std::string_view view) noexcept
{
    while (!view.empty() && isSpaceOrTab(view.front()))
        view.remove_prefix(1);
    while (!view.empty() && isSpaceOrTab(view.back()))
        view.remove_suffix(1);
    return view;
}

[[nodiscard]] bool isYamlNullToken(std::string_view const token) noexcept
{
    return token.empty() || token == "null" || token == "Null" || token == "NULL" || token == "~";
}

[[nodiscard]] bool isYamlTrueToken(std::string_view const token) noexcept
{
    return token == "true" || token == "True" || token == "TRUE";
}

[[nodiscard]] bool isYamlFalseToken(std::string_view const token) noexcept
{
    return token == "false" || token == "False" || token == "FALSE";
}

[[nodiscard]] bool isYamlNanToken(std::string_view const token) noexcept
{
    return token == ".nan" || token == ".NaN" || token == ".NAN";
}

[[nodiscard]] bool isYamlPosInfToken(std::string_view const token) noexcept
{
    return token == ".inf" || token == ".Inf" || token == ".INF" || token == "+.inf" || token == "+.Inf" || token == "+.INF";
}

[[nodiscard]] bool isYamlNegInfToken(std::string_view const token) noexcept
{
    return token == "-.inf" || token == "-.Inf" || token == "-.INF";
}

[[nodiscard]] bool isPlainYamlNumber(std::string_view const token) noexcept
{
    if (isYamlNanToken(token) || isYamlPosInfToken(token) || isYamlNegInfToken(token))
        return true;

    if (token.starts_with("0x"))
    {
        auto const digits = token.substr(2);
        if (digits.empty())
            return false;
        for (char const ch : digits)
        {
            if (parseHexDigit(ch) < 0)
                return false;
        }
        return true;
    }

    if (token.starts_with("0o"))
    {
        auto const digits = token.substr(2);
        if (digits.empty())
            return false;
        for (char const ch : digits)
        {
            if (ch < '0' || ch > '7')
                return false;
        }
        return true;
    }

    std::size_t pos = 0;
    if (!token.empty() && (token[0] == '+' || token[0] == '-'))
        ++pos;

    std::size_t const intStart = pos;
    while (pos != token.size() && token[pos] >= '0' && token[pos] <= '9')
        ++pos;
    bool hasDigits = pos != intStart;

    if (pos != token.size() && token[pos] == '.')
    {
        ++pos;
        std::size_t const fracStart = pos;
        while (pos != token.size() && token[pos] >= '0' && token[pos] <= '9')
            ++pos;
        hasDigits = hasDigits || (pos != fracStart);
    }

    if (!hasDigits)
        return false;

    if (pos != token.size() && (token[pos] == 'e' || token[pos] == 'E'))
    {
        ++pos;
        if (pos != token.size() && (token[pos] == '+' || token[pos] == '-'))
            ++pos;
        std::size_t const expStart = pos;
        while (pos != token.size() && token[pos] >= '0' && token[pos] <= '9')
            ++pos;
        if (pos == expStart)
            return false;
    }

    return pos == token.size();
}

void appendUtf8(std::string& out, std::uint32_t const cp)
{
    if ((cp >= 0xD800U && cp <= 0xDFFFU) || cp > 0x10FFFFU)
        throwYamlException("Invalid Unicode scalar value U+{:04X} in YAML string.", cp);

    if (cp <= 0x7FU)
    {
        out.push_back(static_cast<char>(cp));
    }
    else if (cp <= 0x7FFU)
    {
        out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
    else if (cp <= 0xFFFFU)
    {
        out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
    else
    {
        out.push_back(static_cast<char>(0xF0U | (cp >> 18U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
}

[[nodiscard]] std::uint32_t parseHexEscape(std::string_view const input, std::size_t& pos, std::size_t const digits, char const spec)
{
    if (pos + digits > input.size())
        throwYamlException("Truncated \\{} escape sequence in YAML string.", spec);
    std::uint32_t cp = 0;
    for (std::size_t i = 0; i < digits; ++i)
    {
        int const digit = parseHexDigit(input[pos + i]);
        if (digit < 0)
            throwYamlException("Invalid \\{} escape sequence in YAML string.", spec);
        cp = (cp << 4U) | static_cast<std::uint32_t>(digit);
    }
    pos += digits;
    return cp;
}

[[nodiscard]] std::string parseDoubleQuoted(std::string_view const input, std::size_t& pos)
{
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
                throwYamlException("Unterminated escape sequence in YAML double-quoted string.");
            char const esc = input[pos++];
            switch (esc)
            {
            case '"':
                out.push_back('"');
                break;
            case '\\':
                out.push_back('\\');
                break;
            case '/':
                out.push_back('/');
                break;
            case ' ':
                out.push_back(' ');
                break;
            case 'a':
                out.push_back('\a');
                break;
            case 'b':
                out.push_back('\b');
                break;
            case 'e':
                out.push_back('\x1B');
                break;
            case 'f':
                out.push_back('\f');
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
            case 'v':
                out.push_back('\v');
                break;
            case '0':
                out.push_back('\0');
                break;
            case 'N':
                appendUtf8(out, 0x0085U);
                break;
            case '_':
                appendUtf8(out, 0x00A0U);
                break;
            case 'L':
                appendUtf8(out, 0x2028U);
                break;
            case 'P':
                appendUtf8(out, 0x2029U);
                break;
            case 'x':
                appendUtf8(out, parseHexEscape(input, pos, 2, 'x'));
                break;
            case 'u':
                appendUtf8(out, parseHexEscape(input, pos, 4, 'u'));
                break;
            case 'U':
                appendUtf8(out, parseHexEscape(input, pos, 8, 'U'));
                break;
            default:
                throwYamlException("Unknown escape sequence '\\{}' in YAML string.", esc);
            }
        }
        else
        {
            out.push_back(ch);
        }
    }

    throwYamlException("Unterminated double-quoted YAML string.");
}

[[nodiscard]] std::string parseSingleQuoted(std::string_view const input, std::size_t& pos)
{
    ++pos;
    std::string out;
    while (pos != input.size())
    {
        char const ch = input[pos++];
        if (ch == '\'')
        {
            if (pos != input.size() && input[pos] == '\'')
            {
                out.push_back('\'');
                ++pos;
            }
            else
            {
                return out;
            }
        }
        else
        {
            out.push_back(ch);
        }
    }

    throwYamlException("Unterminated single-quoted YAML string.");
}

[[nodiscard]] constexpr bool canStartQuotedScalar(std::string_view const text, std::size_t const i) noexcept
{
    if (i == 0)
        return true;
    char const prev = text[i - 1];
    return isSpaceOrTab(prev) || prev == '[' || prev == '{' || prev == ',' || prev == ':';
}

/// Strip YAML comments ('#' at start or preceded by whitespace, outside quotes) and trailing whitespace.
[[nodiscard]] std::string stripComment(std::string_view const line)
{
    bool inDouble = false;
    bool inSingle = false;
    std::size_t endPos = line.size();

    for (std::size_t i = 0; i != line.size(); ++i)
    {
        char const ch = line[i];
        if (inDouble)
        {
            if (ch == '\\' && i + 1 != line.size())
                ++i;
            else if (ch == '"')
                inDouble = false;
        }
        else if (inSingle)
        {
            if (ch == '\'')
            {
                // Share `next` between bounds check and lookup so Mull cannot mutate
                // the bounds arithmetic independently of the character index.
                std::size_t const next = i + 1;
                if (next != line.size() && line[next] == '\'')
                    i = next;
                else
                    inSingle = false;
            }
        }
        else
        {
            bool const canStartQuote = canStartQuotedScalar(line, i);
            if (canStartQuote && ch == '"')
            {
                inDouble = true;
            }
            else if (canStartQuote && ch == '\'')
            {
                inSingle = true;
            }
            else if (ch == '#' && (i == 0 || isSpaceOrTab(line[i - 1])))
            {
                endPos = i;
                break;
            }
        }
    }

    return std::string(trimView(line.substr(0, endPos)));
}

/// Find the mapping key-value ':' separator in a block line, or npos if not a mapping entry.
[[nodiscard]] std::size_t findMappingColon(std::string_view const text)
{
    if (text.front() == '"')
    {
        std::size_t pos = 0;
        (void)parseDoubleQuoted(text, pos);
        while (pos != text.size() && isSpaceOrTab(text[pos]))
            ++pos;
        if (pos != text.size() && text[pos] == ':' && (pos + 1 == text.size() || isSpaceOrTab(text[pos + 1])))
            return pos;
        return std::string_view::npos;
    }

    if (text.front() == '\'')
    {
        std::size_t pos = 0;
        (void)parseSingleQuoted(text, pos);
        while (pos != text.size() && isSpaceOrTab(text[pos]))
            ++pos;
        if (pos != text.size() && text[pos] == ':' && (pos + 1 == text.size() || isSpaceOrTab(text[pos + 1])))
            return pos;
        return std::string_view::npos;
    }

    for (std::size_t i = 0; i != text.size(); ++i)
    {
        if (text[i] == ':' && (i + 1 == text.size() || isSpaceOrTab(text[i + 1])))
            return i;
    }
    return std::string_view::npos;
}

[[nodiscard]] std::string parseKeyToken(std::string_view const rawKey)
{
    auto const trimmed = trimView(rawKey);
    if (trimmed.empty())
        throwYamlException("Empty YAML mapping key is not allowed.");

    if (trimmed.front() == '"')
    {
        std::size_t pos = 0;
        return parseDoubleQuoted(trimmed, pos);
    }

    if (trimmed.front() == '\'')
    {
        std::size_t pos = 0;
        return parseSingleQuoted(trimmed, pos);
    }

    return std::string(trimmed);
}

[[nodiscard]] detail::YamlNode parseScalarNode(std::string_view const raw)
{
    auto const token = trimView(raw);
    detail::YamlNode node;

    if (token.starts_with("!some:"))
    {
        auto const spacePos = token.find(' ');
        if (spacePos == std::string_view::npos)
            throwYamlException("Malformed !some tag '{}'.", token);

        auto const depthView = token.substr(6, spacePos - 6);
        std::size_t depth = 0;
        auto const res = std::from_chars(depthView.data(), depthView.data() + depthView.size(), depth);
        if (res.ec != std::errc{} || res.ptr != depthView.data() + depthView.size() || depth == 0)
            throwYamlException("Invalid !some nesting depth in '{}'.", token);

        auto const valueView = trimView(token.substr(spacePos + 1));
        if (!isYamlNullToken(valueView))
            throwYamlException("Expected null after !some tag in '{}'.", token);

        node.kind = detail::YamlNode::Kind::Null;
        node.someDepth = depth;
        return node;
    }

    if (!token.empty() && token.front() == '"')
    {
        std::size_t pos = 0;
        node.scalar = parseDoubleQuoted(token, pos);
        if (pos != token.size())
            throwYamlException("Unexpected trailing characters after double-quoted YAML string '{}'.", token);
        node.kind = detail::YamlNode::Kind::Scalar;
        node.isQuoted = true;
        return node;
    }

    if (!token.empty() && token.front() == '\'')
    {
        std::size_t pos = 0;
        node.scalar = parseSingleQuoted(token, pos);
        if (pos != token.size())
            throwYamlException("Unexpected trailing characters after single-quoted YAML string '{}'.", token);
        node.kind = detail::YamlNode::Kind::Scalar;
        node.isQuoted = true;
        return node;
    }

    if (isYamlNullToken(token))
    {
        node.kind = detail::YamlNode::Kind::Null;
        return node;
    }

    node.kind = detail::YamlNode::Kind::Scalar;
    node.isQuoted = false;
    node.scalar = std::string(token);
    return node;
}

void skipFlowWhitespace(std::string_view const text, std::size_t& pos) noexcept
{
    while (pos != text.size() && isAsciiWhitespace(text[pos]))
        ++pos;
}

// Keep the recursion bound conservative enough that MSVC Debug + ASan
// (1 MiB default Windows thread stack) cannot overflow before tripping it.
constexpr std::size_t kMaxNestingDepth = 64;

[[nodiscard]] detail::YamlNode parseFlowNode(std::string_view const text, std::size_t& pos, std::size_t const depth = 0);

void insertMappingEntry(detail::YamlNode& mapNode, std::string key, detail::YamlNode value)
{
    if (!mapNode.mappingKeys.insert(key).second)
        throwYamlException("Duplicate key '{}' in YAML mapping.", key);
    mapNode.mapping.emplace_back(std::move(key), std::move(value));
}

[[nodiscard]] detail::YamlNode parseFlowSequence(std::string_view const text, std::size_t& pos, std::size_t const depth)
{
    ++pos; // consume '['
    detail::YamlNode node;
    node.kind = detail::YamlNode::Kind::Sequence;

    skipFlowWhitespace(text, pos);
    if (pos != text.size() && text[pos] == ']')
    {
        ++pos;
        return node;
    }

    while (true)
    {
        skipFlowWhitespace(text, pos);
        if (pos == text.size())
            throwYamlException("Unterminated YAML flow sequence.");

        node.sequence.push_back(parseFlowNode(text, pos, depth));
        skipFlowWhitespace(text, pos);
        if (pos == text.size())
            throwYamlException("Unterminated YAML flow sequence.");

        if (text[pos] == ']')
        {
            ++pos;
            return node;
        }
        if (text[pos] != ',')
            throwYamlException("Expected ',' or ']' in YAML flow sequence.");
        ++pos;

        skipFlowWhitespace(text, pos);
        if (pos != text.size() && text[pos] == ']')
        {
            ++pos;
            return node;
        }
    }
}

[[nodiscard]] detail::YamlNode parseFlowMapping(std::string_view const text, std::size_t& pos, std::size_t const depth)
{
    ++pos; // consume '{'
    detail::YamlNode node;
    node.kind = detail::YamlNode::Kind::Mapping;

    skipFlowWhitespace(text, pos);
    if (pos != text.size() && text[pos] == '}')
    {
        ++pos;
        return node;
    }

    while (true)
    {
        skipFlowWhitespace(text, pos);
        if (pos == text.size())
            throwYamlException("Unterminated YAML flow mapping.");

        std::string key;
        if (text[pos] == '"')
        {
            key = parseDoubleQuoted(text, pos);
        }
        else if (text[pos] == '\'')
        {
            key = parseSingleQuoted(text, pos);
        }
        else
        {
            std::size_t const start = pos;
            while (pos != text.size() && text[pos] != ':' && text[pos] != ',' && text[pos] != '}')
                ++pos;
            key = std::string(trimView(text.substr(start, pos - start)));
            if (key.empty())
                throwYamlException("Empty key in YAML flow mapping.");
        }

        skipFlowWhitespace(text, pos);
        if (pos == text.size() || text[pos] != ':')
            throwYamlException("Expected ':' after key '{}' in YAML flow mapping.", key);
        ++pos;

        skipFlowWhitespace(text, pos);
        // Empty values before ',' or '}' fall through to parseFlowNode(), which
        // yields an empty slice that parseScalarNode() resolves to Null (removing
        // the redundant pre-check avoids an equivalent Mull mutant).
        auto value = parseFlowNode(text, pos, depth);

        insertMappingEntry(node, std::move(key), std::move(value));

        skipFlowWhitespace(text, pos);
        if (pos == text.size())
            throwYamlException("Unterminated YAML flow mapping.");

        if (text[pos] == '}')
        {
            ++pos;
            return node;
        }
        if (text[pos] != ',')
            throwYamlException("Expected ',' or '}' in YAML flow mapping.");
        ++pos;

        skipFlowWhitespace(text, pos);
        if (pos != text.size() && text[pos] == '}')
        {
            ++pos;
            return node;
        }
    }
}

[[nodiscard]] detail::YamlNode parseFlowNode(std::string_view const text, std::size_t& pos, std::size_t const depth)
{
    if (depth == kMaxNestingDepth)
        throwYamlException("Maximum YAML nesting depth ({}) exceeded.", kMaxNestingDepth);

    skipFlowWhitespace(text, pos);
    if (pos == text.size())
        throwYamlException("Unexpected end of YAML flow expression.");

    if (text[pos] == '[' || text[pos] == '{')
    {
        std::size_t const nextDepth = depth + 1;
        return text[pos] == '[' ? parseFlowSequence(text, pos, nextDepth) : parseFlowMapping(text, pos, nextDepth);
    }

    if (text[pos] == '"')
    {
        detail::YamlNode node;
        node.kind = detail::YamlNode::Kind::Scalar;
        node.isQuoted = true;
        node.scalar = parseDoubleQuoted(text, pos);
        return node;
    }

    if (text[pos] == '\'')
    {
        detail::YamlNode node;
        node.kind = detail::YamlNode::Kind::Scalar;
        node.isQuoted = true;
        node.scalar = parseSingleQuoted(text, pos);
        return node;
    }

    std::size_t const start = pos;
    while (pos != text.size() && text[pos] != ',' && text[pos] != ']' && text[pos] != '}')
        ++pos;
    return parseScalarNode(text.substr(start, pos - start));
}

[[nodiscard]] detail::YamlNode parseFullFlowValue(std::string_view const text, std::size_t const depth)
{
    std::size_t pos = 0;
    auto node = parseFlowNode(text, pos, depth);
    skipFlowWhitespace(text, pos);
    if (pos != text.size())
        throwYamlException("Unexpected trailing characters in YAML flow value '{}'.", text);
    return node;
}

void updateFlowBalance(std::string_view const chunk, bool& inDouble, bool& inSingle, int& balance) noexcept
{
    for (std::size_t i = 0; i != chunk.size(); ++i)
    {
        char const ch = chunk[i];
        if (inDouble)
        {
            std::size_t const next = i + 1;
            if (ch == '\\' && next != chunk.size())
                i = next;
            else if (ch == '"')
                inDouble = false;
        }
        else if (inSingle)
        {
            if (ch == '\'')
            {
                std::size_t const next = i + 1;
                if (next != chunk.size() && chunk[next] == '\'')
                    i = next;
                else
                    inSingle = false;
            }
        }
        else
        {
            bool const canStartQuote = canStartQuotedScalar(chunk, i);
            if (canStartQuote && ch == '"')
                inDouble = true;
            else if (canStartQuote && ch == '\'')
                inSingle = true;
            else if (ch == '[' || ch == '{')
                ++balance;
            else if (ch == ']' || ch == '}')
                --balance;
        }
    }
}

[[nodiscard]] std::string collectFlowValue(std::vector<YamlLine> const& lines, std::size_t& idx, std::string_view const firstChunk)
{
    std::string combined(firstChunk);
    bool inDouble = false;
    bool inSingle = false;
    int balance = 0;
    updateFlowBalance(firstChunk, inDouble, inSingle, balance);

    while (balance > 0 && idx != lines.size())
    {
        combined.push_back(' ');
        combined.append(lines[idx].text);
        updateFlowBalance(lines[idx].text, inDouble, inSingle, balance);
        ++idx;
    }

    return combined;
}

[[nodiscard]] detail::YamlNode parseBlockNode(std::vector<YamlLine>& lines, std::size_t& idx, std::size_t const depth = 0);

[[nodiscard]] detail::YamlNode parseBlockMapping(std::vector<YamlLine>& lines, std::size_t& idx, std::size_t const mapIndent, std::size_t const depth)
{
    detail::YamlNode node;
    node.kind = detail::YamlNode::Kind::Mapping;

    while (idx != lines.size() && lines[idx].indent == mapIndent)
    {
        auto const& line = lines[idx];
        auto const colonPos = findMappingColon(line.text);
        if (colonPos == std::string_view::npos)
            throwYamlException("Expected ':' in YAML mapping entry '{}'.", line.text);

        auto key = parseKeyToken(std::string_view(line.text).substr(0, colonPos));
        auto const remainder = trimView(std::string_view(line.text).substr(colonPos + 1));
        ++idx;

        detail::YamlNode value;
        if (remainder.empty())
        {
            if (idx != lines.size() && lines[idx].indent > mapIndent)
            {
                value = parseBlockNode(lines, idx, depth);
            }
            else if (idx != lines.size() && lines[idx].indent == mapIndent && (lines[idx].text == "-" || lines[idx].text.starts_with("- ")))
            {
                value = parseBlockNode(lines, idx, depth);
            }
            else
            {
                value.kind = detail::YamlNode::Kind::Null;
            }
        }
        else if (remainder.front() == '{' || remainder.front() == '[')
        {
            value = parseFullFlowValue(collectFlowValue(lines, idx, remainder), depth);
        }
        else
        {
            value = parseScalarNode(remainder);
        }

        insertMappingEntry(node, std::move(key), std::move(value));
    }

    return node;
}

[[nodiscard]] detail::YamlNode parseBlockSequence(std::vector<YamlLine>& lines, std::size_t& idx, std::size_t const seqIndent, std::size_t const depth)
{
    detail::YamlNode node;
    node.kind = detail::YamlNode::Kind::Sequence;

    while (idx != lines.size() && lines[idx].indent == seqIndent && (lines[idx].text == "-" || lines[idx].text.starts_with("- ")))
    {
        auto const& line = lines[idx];
        if (line.text == "-")
        {
            ++idx;
            if (idx != lines.size() && lines[idx].indent > seqIndent)
                node.sequence.push_back(parseBlockNode(lines, idx, depth));
            else
                node.sequence.push_back(detail::YamlNode{});
            continue;
        }

        std::string_view rest = std::string_view(line.text).substr(2);
        std::size_t extraSpaces = 0;
        while (extraSpaces != rest.size() && rest[extraSpaces] == ' ')
            ++extraSpaces;
        rest.remove_prefix(extraSpaces);
        std::size_t const itemIndent = seqIndent + 2 + extraSpaces;

        if (rest.front() == '{' || rest.front() == '[')
        {
            std::string const firstChunk(rest);
            ++idx;
            node.sequence.push_back(parseFullFlowValue(collectFlowValue(lines, idx, firstChunk), depth));
        }
        else if (rest == "-" || rest.starts_with("- "))
        {
            // Compact nested block sequence (e.g. "- - 1\n  - 2"): rewrite the current line
            // to the inner sequence item at itemIndent and delegate to parseBlockNode.
            lines[idx] = YamlLine{itemIndent, std::string(rest)};
            node.sequence.push_back(parseBlockNode(lines, idx, depth));
        }
        else if (findMappingColon(rest) != std::string_view::npos)
        {
            // Inline mapping inside sequence item (e.g. "- first: 1\n  second: 2")
            auto const colonPos = findMappingColon(rest);
            auto key = parseKeyToken(rest.substr(0, colonPos));
            auto const remainder = trimView(rest.substr(colonPos + 1));
            ++idx;

            detail::YamlNode mapNode;
            mapNode.kind = detail::YamlNode::Kind::Mapping;

            detail::YamlNode firstVal;
            if (remainder.empty())
            {
                if (idx != lines.size() &&
                    (lines[idx].indent > itemIndent || (lines[idx].indent == itemIndent && (lines[idx].text == "-" || lines[idx].text.starts_with("- ")))))
                    firstVal = parseBlockNode(lines, idx, depth);
                else
                    firstVal.kind = detail::YamlNode::Kind::Null;
            }
            else if (remainder.front() == '{' || remainder.front() == '[')
            {
                firstVal = parseFullFlowValue(collectFlowValue(lines, idx, remainder), depth);
            }
            else
            {
                firstVal = parseScalarNode(remainder);
            }
            insertMappingEntry(mapNode, std::move(key), std::move(firstVal));

            if (idx != lines.size() && lines[idx].indent == itemIndent)
            {
                auto restMap = parseBlockMapping(lines, idx, itemIndent, depth);
                for (auto& entry : restMap.mapping)
                    insertMappingEntry(mapNode, std::move(entry.first), std::move(entry.second));
            }
            node.sequence.push_back(std::move(mapNode));
        }
        else
        {
            ++idx;
            node.sequence.push_back(parseScalarNode(rest));
        }
    }

    return node;
}

[[nodiscard]] detail::YamlNode parseBlockNode(std::vector<YamlLine>& lines, std::size_t& idx, std::size_t const depth)
{
    if (depth == kMaxNestingDepth)
        throwYamlException("Maximum YAML nesting depth ({}) exceeded.", kMaxNestingDepth);

    auto const& line = lines[idx];
    if (line.text.front() == '{' || line.text.front() == '[')
    {
        std::string const firstChunk = line.text;
        ++idx;
        return parseFullFlowValue(collectFlowValue(lines, idx, firstChunk), depth);
    }

    std::size_t const nextDepth = depth + 1;
    if (line.text == "-" || line.text.starts_with("- "))
        return parseBlockSequence(lines, idx, line.indent, nextDepth);

    if (findMappingColon(line.text) != std::string_view::npos)
        return parseBlockMapping(lines, idx, line.indent, nextDepth);

    auto node = parseScalarNode(line.text);
    ++idx;
    return node;
}

template <std::floating_point Float>
[[nodiscard]] Float parseFloatingPointToken(std::string const& token)
{
    if (isYamlNanToken(token))
        return std::numeric_limits<Float>::quiet_NaN();
    if (isYamlPosInfToken(token))
        return std::numeric_limits<Float>::infinity();
    if (isYamlNegInfToken(token))
        return -std::numeric_limits<Float>::infinity();

    std::string_view view = token;
    if (view.starts_with('+') && !view.starts_with("+-"))
        view.remove_prefix(1);

#if defined(__cpp_lib_to_chars) && (__cpp_lib_to_chars >= 201611L)
    Float value{};
    auto const* const begin = view.data();
    auto const* const end = view.data() + view.size();
    auto const result = std::from_chars(begin, end, value);
    if (result.ec != std::errc{} || result.ptr != end)
        throwYamlException("Unable to convert '{}' to floating point representation.", token);
    return value;
#else
    std::string const copy(view);
    errno = 0;
    char* endPtr = nullptr;
    Float value{};
    if constexpr (std::same_as<Float, float>)
        value = std::strtof(copy.c_str(), &endPtr);
    else if constexpr (std::same_as<Float, double>)
        value = std::strtod(copy.c_str(), &endPtr);
    else
        value = std::strtold(copy.c_str(), &endPtr);
    if (copy.empty() || errno == ERANGE || endPtr != copy.c_str() + copy.size())
        throwYamlException("Unable to convert '{}' to floating point representation.", token);
    return value;
#endif
}

} // namespace

YamlReader::YamlReader(std::istream& stream, BinaryEncoding const binaryEncoding) noexcept
    : mStream(stream)
    , mBinaryEncoding(binaryEncoding)
    , mInitialUncaughtExceptions(std::uncaught_exceptions())
{}

YamlReader::YamlReader(YamlReader&&) noexcept = default;
YamlReader& YamlReader::operator=(YamlReader&&) noexcept = default;
YamlReader::~YamlReader() = default;

void YamlReader::ensureParsed()
{
    if (mParsed)
        return;

    std::vector<YamlLine> lines;
    std::string rawLine;
    while (std::getline(mStream.get(), rawLine))
    {
        if (!rawLine.empty() && rawLine.back() == '\r')
            rawLine.pop_back();

        std::size_t indent = 0;
        while (indent != rawLine.size() && rawLine[indent] == ' ')
            ++indent;

        if (indent != rawLine.size() && rawLine[indent] == '\t')
            throwYamlException("Tab indentation is not allowed in YAML.");

        auto cleaned = stripComment(std::string_view(rawLine).substr(indent));
        if (cleaned.empty())
            continue;

        if (indent == 0 && cleaned == "---" && lines.empty())
            continue;

        if (indent == 0 && cleaned == "...")
            break;

        lines.push_back(YamlLine{indent, std::move(cleaned)});
    }

    if (mStream.get().bad())
        throwYamlException("Error reading from YAML stream.");

    if (lines.empty())
        throwYamlException("Unexpected end of YAML stream.");

    std::size_t idx = 0;
    mRoot = std::make_unique<detail::YamlNode>(parseBlockNode(lines, idx));
    if (idx != lines.size())
        throwYamlException("Unexpected trailing content '{}' in YAML stream.", lines[idx].text);

    mParsed = true;
    mCurrentNode = mRoot.get();
}

detail::YamlNode const* YamlReader::peekCurrentNode()
{
    ensureParsed();
    if (mCurrentNode != nullptr)
        return mCurrentNode;

    if (!mFrames.empty() && mFrames.back().kind == Frame::Kind::Sequence)
    {
        auto& frame = mFrames.back();
        if (frame.index == frame.node->sequence.size())
            throwYamlException("Unexpected end of YAML sequence.");
        mCurrentNode = &frame.node->sequence[frame.index];
        ++frame.index;
        return mCurrentNode;
    }

    throwYamlException("No YAML value available to read.");
}

detail::YamlNode const* YamlReader::consumeCurrentNode()
{
    detail::YamlNode const* const node = peekCurrentNode();
    mCurrentNode = nullptr;
    return node;
}

bool YamlReader::isAtEndSequence() const noexcept
{
    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
        return true;
    return mFrames.back().index == mFrames.back().node->sequence.size();
}

std::string YamlReader::readPlainScalarToken(std::string_view const targetType)
{
    detail::YamlNode const* const node = consumeCurrentNode();
    if (node->kind != detail::YamlNode::Kind::Scalar || node->isQuoted)
        throwYamlException("Expected plain YAML scalar for {} representation.", targetType);
    return node->scalar;
}

bool YamlReader::readBool()
{
    auto const token = readPlainScalarToken("boolean");
    if (isYamlTrueToken(token))
        return true;
    if (isYamlFalseToken(token))
        return false;
    throwYamlException("Unable to convert '{}' to boolean representation.", token);
}

float YamlReader::readFloat()
{
    return parseFloatingPointToken<float>(readPlainScalarToken("floating point"));
}

double YamlReader::readDouble()
{
    return parseFloatingPointToken<double>(readPlainScalarToken("floating point"));
}

long double YamlReader::readLongDouble()
{
    return parseFloatingPointToken<long double>(readPlainScalarToken("floating point"));
}

std::string YamlReader::readString()
{
    detail::YamlNode const* const node = consumeCurrentNode();
    if (node->kind != detail::YamlNode::Kind::Scalar)
        throwYamlException("Unable to convert non-scalar YAML node to string representation.");

    if (!node->isQuoted && (isYamlTrueToken(node->scalar) || isYamlFalseToken(node->scalar) || isPlainYamlNumber(node->scalar)))
        throwYamlException("Unable to convert '{}' to string representation.", node->scalar);

    return node->scalar;
}

std::vector<std::byte> YamlReader::readBytes()
{
    auto const encoded = readString();
    try
    {
        return decodeBinary(encoded, mBinaryEncoding);
    }
    catch (std::exception const& e)
    {
        throwYamlException("Failed to decode binary string: {}", e.what());
    }
}

void YamlReader::beginComposite()
{
    detail::YamlNode const* const node = consumeCurrentNode();
    if (node->kind != detail::YamlNode::Kind::Mapping)
        throwYamlException("Expected YAML mapping for composite.");
    mFrames.push_back(Frame{Frame::Kind::Composite, node, 0});
}

void YamlReader::endComposite()
{
    if (std::uncaught_exceptions() > mInitialUncaughtExceptions)
    {
        while (!mFrames.empty() && mFrames.back().kind != Frame::Kind::Composite)
            mFrames.pop_back();
        if (!mFrames.empty())
            mFrames.pop_back();
        mCurrentNode = nullptr;
        mUnwrappingSome = false;
        mRemainingSomeDepth = 0;
        return;
    }

    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwYamlException("endComposite() called without a matching beginComposite().");
    mFrames.pop_back();
}

void YamlReader::beginValue(std::string_view const key)
{
    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Composite)
        throwYamlException("beginValue() called outside of a composite.");

    auto const& mapping = mFrames.back().node->mapping;
    for (auto const& [entryKey, entryValue] : mapping)
    {
        if (entryKey == key)
        {
            mCurrentNode = &entryValue;
            return;
        }
    }

    throwYamlException("Key '{}' not found in YAML mapping.", key);
}

void YamlReader::endValue() {}

std::optional<std::size_t> YamlReader::beginSequence()
{
    detail::YamlNode const* const node = consumeCurrentNode();
    if (node->kind != detail::YamlNode::Kind::Sequence)
        throwYamlException("Expected YAML sequence.");
    mFrames.push_back(Frame{Frame::Kind::Sequence, node, 0});
    return node->sequence.size();
}

void YamlReader::endSequence()
{
    if (mFrames.empty() || mFrames.back().kind != Frame::Kind::Sequence)
        throwYamlException("endSequence() called without a matching beginSequence().");

    if (!isAtEndSequence())
        throwYamlException("Expected end of YAML sequence, but additional elements remain.");

    mFrames.pop_back();
}

bool YamlReader::beginNullable()
{
    detail::YamlNode const* const node = peekCurrentNode();
    if (mUnwrappingSome)
    {
        if (mRemainingSomeDepth == 0)
        {
            mUnwrappingSome = false;
            (void)consumeCurrentNode();
            return true;
        }
        --mRemainingSomeDepth;
        return false;
    }

    if (node->kind == detail::YamlNode::Kind::Null)
    {
        if (node->someDepth == 0)
        {
            (void)consumeCurrentNode();
            return true;
        }
        mUnwrappingSome = true;
        mRemainingSomeDepth = node->someDepth - 1;
        return false;
    }

    return false;
}

void YamlReader::endNullable() {}

} // namespace morpheus::serialisation
