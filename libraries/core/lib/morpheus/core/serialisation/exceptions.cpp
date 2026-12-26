#include "morpheus/core/base/exceptions.hpp"
#include "morpheus/core/conformance/stacktrace.hpp"
#include "morpheus/core/serialisation/exceptions.hpp"

#include <boost/exception/exception.hpp>

namespace morpheus::serialisation
{

void throwBinaryException(std::string_view message)
{
    // Boost.Exception wraps std::runtime_error to attach diagnostic information.
    // NOLINTNEXTLINE(misc-throw-by-value-catch-by-reference, cert-err09-cpp, cert-err61-cpp, bugprone-exception-copy-constructor-throws, cert-err60-cpp)
    throw boost::enable_error_info(BinaryException(std::string(message))) << ExceptionInfo(MORPHEUS_CURRENT_STACKTRACE);
}

void throwJsonException(std::string_view message)
{
    // Boost.Exception wraps std::runtime_error to attach diagnostic information.
    // NOLINTNEXTLINE(misc-throw-by-value-catch-by-reference, cert-err09-cpp, cert-err61-cpp, bugprone-exception-copy-constructor-throws, cert-err60-cpp)
    throw boost::enable_error_info(JsonException(std::string(message))) << ExceptionInfo(MORPHEUS_CURRENT_STACKTRACE);
}

void throwMsgPackException(std::string_view message)
{
    // Boost.Exception wraps std::runtime_error to attach diagnostic information.
    // NOLINTNEXTLINE(misc-throw-by-value-catch-by-reference, cert-err09-cpp, cert-err61-cpp, bugprone-exception-copy-constructor-throws, cert-err60-cpp)
    throw boost::enable_error_info(MsgPackException(std::string(message))) << ExceptionInfo(MORPHEUS_CURRENT_STACKTRACE);
}

void throwTextException(std::string_view message)
{
    // Boost.Exception wraps std::runtime_error to attach diagnostic information.
    // NOLINTNEXTLINE(misc-throw-by-value-catch-by-reference, cert-err09-cpp, cert-err61-cpp, bugprone-exception-copy-constructor-throws, cert-err60-cpp)
    throw boost::enable_error_info(TextException(std::string(message))) << ExceptionInfo(MORPHEUS_CURRENT_STACKTRACE);
}

void throwSexpException(std::string_view message)
{
    // Boost.Exception wraps std::runtime_error to attach diagnostic information.
    // NOLINTNEXTLINE(misc-throw-by-value-catch-by-reference, cert-err09-cpp, cert-err61-cpp, bugprone-exception-copy-constructor-throws, cert-err60-cpp)
    throw boost::enable_error_info(SexpException(std::string(message))) << ExceptionInfo(MORPHEUS_CURRENT_STACKTRACE);
}

void throwXmlException(std::string_view message)
{
    // Boost.Exception wraps std::runtime_error to attach diagnostic information.
    // NOLINTNEXTLINE(misc-throw-by-value-catch-by-reference, cert-err09-cpp, cert-err61-cpp, bugprone-exception-copy-constructor-throws, cert-err60-cpp)
    throw boost::enable_error_info(XmlException(std::string(message))) << ExceptionInfo(MORPHEUS_CURRENT_STACKTRACE);
}

void throwYamlException(std::string_view message)
{
    // Boost.Exception wraps std::runtime_error to attach diagnostic information.
    // NOLINTNEXTLINE(misc-throw-by-value-catch-by-reference, cert-err09-cpp, cert-err61-cpp, bugprone-exception-copy-constructor-throws, cert-err60-cpp)
    throw boost::enable_error_info(YamlException(std::string(message))) << ExceptionInfo(MORPHEUS_CURRENT_STACKTRACE);
}

} // namespace morpheus::serialisation
