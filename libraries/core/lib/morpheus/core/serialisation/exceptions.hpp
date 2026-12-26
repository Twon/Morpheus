#pragma once

#include "morpheus/core/base/cold.hpp"
#include "morpheus/core/base/export.hpp"
#include <morpheus/core/conformance/format.hpp> // IWYU pragma: export

#include <stdexcept>
#include <string>
#include <string_view>

namespace morpheus::serialisation
{

/// \class BinaryException
///     Exception type to be thrown for errors when parsing binary.
class MORPHEUSCORE_EXPORT BinaryException : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// \class JsonException
///     Exception type to be thrown for errors when parsing JSON.
class MORPHEUSCORE_EXPORT JsonException : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// \class MsgPackException
///     Exception type to be thrown for errors when reading or writing MessagePack serialisations.
class MORPHEUSCORE_EXPORT MsgPackException : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// \class TextException
///     Exception type to be thrown for errors when reading or writing text serialisations.
class MORPHEUSCORE_EXPORT TextException : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// \class SexpException
///     Exception type to be thrown for errors when reading or writing S-expression serialisations.
class MORPHEUSCORE_EXPORT SexpException : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// \class XmlException
///     Exception type to be thrown for errors when reading or writing XML serialisations.
class MORPHEUSCORE_EXPORT XmlException : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// \class YamlException
///     Exception type to be thrown for errors when reading or writing YAML serialisations.
class MORPHEUSCORE_EXPORT YamlException : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// Throws a std::runtime_error derived binary exception with the attached message.
MORPHEUSCORE_EXPORT [[noreturn]] MORPHEUS_FUNCTION_COLD void throwBinaryException(std::string_view message);

/// Throws a std::runtime_error derived Json exception with the attached message.
MORPHEUSCORE_EXPORT [[noreturn]] MORPHEUS_FUNCTION_COLD void throwJsonException(std::string_view message);

/// Throws a std::runtime_error derived MsgPack exception with the attached message.
MORPHEUSCORE_EXPORT [[noreturn]] MORPHEUS_FUNCTION_COLD void throwMsgPackException(std::string_view message);

/// Throws a std::runtime_error derived Text exception with the attached message.
MORPHEUSCORE_EXPORT [[noreturn]] MORPHEUS_FUNCTION_COLD void throwTextException(std::string_view message);

/// Throws a std::runtime_error derived Sexp exception with the attached message.
MORPHEUSCORE_EXPORT [[noreturn]] MORPHEUS_FUNCTION_COLD void throwSexpException(std::string_view message);

/// Throws a std::runtime_error derived XML exception with the attached message.
MORPHEUSCORE_EXPORT [[noreturn]] MORPHEUS_FUNCTION_COLD void throwXmlException(std::string_view message);

/// Throws a std::runtime_error derived YAML exception with the attached message.
MORPHEUSCORE_EXPORT [[noreturn]] MORPHEUS_FUNCTION_COLD void throwYamlException(std::string_view message);

/// Throws a BinaryException with the attached formatted message.
/// \param[in] fmt
///      Format string specifying message output.
/// \param[in] args
///     Arguments to be fed into the formatted message output
template <class... Args>
[[noreturn]] MORPHEUS_FUNCTION_COLD void throwBinaryException(conf::fmt::format_string<Args...> fmt, Args&&... args)
{
    throwBinaryException(conf::fmt::vformat(fmt.get(), conf::fmt::make_format_args(args...)));
}

/// Throws a JsonException with the attached formatted message.
/// \param[in] fmt
///      Format string specifying message output.
/// \param[in] args
///     Arguments to be fed into the formatted message output
template <class... Args>
[[noreturn]] MORPHEUS_FUNCTION_COLD void throwJsonException(conf::fmt::format_string<Args...> fmt, Args&&... args)
{
    throwJsonException(conf::fmt::vformat(fmt.get(), conf::fmt::make_format_args(args...)));
}

/// Throws a MsgPackException with the attached formatted message.
/// \param[in] fmt
///      Format string specifying message output.
/// \param[in] args
///     Arguments to be fed into the formatted message output
template <class... Args>
[[noreturn]] MORPHEUS_FUNCTION_COLD void throwMsgPackException(conf::fmt::format_string<Args...> fmt, Args&&... args)
{
    throwMsgPackException(conf::fmt::vformat(fmt.get(), conf::fmt::make_format_args(args...)));
}

/// Throws a TextException with the attached formatted message.
/// \param[in] fmt
///      Format string specifying message output.
/// \param[in] args
///     Arguments to be fed into the formatted message output
template <class... Args>
[[noreturn]] MORPHEUS_FUNCTION_COLD void throwTextException(conf::fmt::format_string<Args...> fmt, Args&&... args)
{
    throwTextException(conf::fmt::vformat(fmt.get(), conf::fmt::make_format_args(args...)));
}

/// Throws a SexpException with the attached formatted message.
/// \param[in] fmt
///      Format string specifying message output.
/// \param[in] args
///     Arguments to be fed into the formatted message output
template <class... Args>
[[noreturn]] MORPHEUS_FUNCTION_COLD void throwSexpException(conf::fmt::format_string<Args...> fmt, Args&&... args)
{
    throwSexpException(conf::fmt::vformat(fmt.get(), conf::fmt::make_format_args(args...)));
}

/// Throws an XmlException with the attached formatted message.
/// \param[in] fmt
///      Format string specifying message output.
/// \param[in] args
///     Arguments to be fed into the formatted message output
template <class... Args>
[[noreturn]] MORPHEUS_FUNCTION_COLD void throwXmlException(conf::fmt::format_string<Args...> fmt, Args&&... args)
{
    throwXmlException(conf::fmt::vformat(fmt.get(), conf::fmt::make_format_args(args...)));
}

/// Throws a YamlException with the attached formatted message.
/// \param[in] fmt
///      Format string specifying message output.
/// \param[in] args
///     Arguments to be fed into the formatted message output
template <class... Args>
[[noreturn]] MORPHEUS_FUNCTION_COLD void throwYamlException(conf::fmt::format_string<Args...> fmt, Args&&... args)
{
    throwYamlException(conf::fmt::vformat(fmt.get(), conf::fmt::make_format_args(args...)));
}

} // namespace morpheus::serialisation
