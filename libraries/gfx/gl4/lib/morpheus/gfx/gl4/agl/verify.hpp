#pragma once

#include <morpheus/gfx/gl4/prerequisites.hpp>

#include <libassert/assert.hpp>

#include <string>

namespace morpheus::gfx::gl4::agl
{

/// Get the message containing the error string for a CGLError code.
[[nodiscard]] inline auto getErrorMessage(CGLError const error) -> std::string
{
    char const* const message = CGLErrorString(error);
    return message ? std::string{message} : std::string{"Unknown CGL error"};
}

/// \def MORPHEUS_AGL_VERIFY
///     Verifies that a CGL call returns kCGLNoError.
#define MORPHEUS_AGL_VERIFY(expr)                                                   \
    do                                                                              \
    {                                                                               \
        CGLError const morpheusAglError = (expr);                                   \
        ASSERT(morpheusAglError == kCGLNoError, getErrorMessage(morpheusAglError)); \
    }                                                                               \
    while (false)

} // namespace morpheus::gfx::gl4::agl
