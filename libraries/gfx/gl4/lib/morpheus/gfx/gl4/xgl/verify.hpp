#pragma once

#include <morpheus/gfx/gl4/prerequisites.hpp>

#include <libassert/assert.hpp>

#include <string>

namespace morpheus::gfx::gl4::xgl
{

/// Get a descriptive message for a GLX error code (such as GLX_BAD_SCREEN, GLX_BAD_ATTRIBUTE, etc.).
[[nodiscard]] auto getErrorMessage(int errorCode) -> std::string;

/// \def MORPHEUS_XGL_VERIFY
///     Verifies that a GLX/X11 call succeeds.
#define MORPHEUS_XGL_VERIFY(expr) ASSERT((expr), "GLX operation failed")

} // namespace morpheus::gfx::gl4::xgl
