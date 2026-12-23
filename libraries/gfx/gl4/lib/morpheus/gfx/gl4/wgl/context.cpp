#include <morpheus/core/conformance/bit_cast.hpp>
#include <morpheus/core/conformance/format.hpp>
#include <morpheus/gfx/gl4/prerequisites.hpp>
#include <morpheus/gfx/gl4/wgl/context.hpp>
#include <morpheus/gfx/gl4/wgl/verify.hpp>

#include <libassert/assert.hpp>

#include <cstdint>
#include <utility>

namespace morpheus::gfx::gl4::wgl
{

namespace
{

template <typename T>
using WGLExpected = conf::exp::expected<T, std::string>;

auto createDC(HWND const window) -> WGLExpected<detail::DeviceContext>
{
    DEBUG_ASSERT(window);
    auto const hDC = GetDC(window);
    if (!hDC)
        return conf::exp::unexpected(getLastErrorMessage());
    return detail::DeviceContext(hDC, {[window](HDC const dc) { ReleaseDC(window, dc); }});
}

auto choosePixelFormat(HDC const hdc, PIXELFORMATDESCRIPTOR const& pfd) -> WGLExpected<int>
{
    if (auto const format = ChoosePixelFormat(hdc, &pfd); format == 0)
        return conf::exp::unexpected(conf::fmt::format("Failed to choose pixel format: {}", getLastErrorMessage()));
    else
        return format;
}

auto setPixelFormat(HDC hdc, int format) -> WGLExpected<void>
{
    PIXELFORMATDESCRIPTOR pfd;
    if (!DescribePixelFormat(hdc, format, sizeof(pfd), &pfd))
        return conf::exp::unexpected(conf::fmt::format("Failed to describe pixel format: {}", getLastErrorMessage()));

    if (!SetPixelFormat(hdc, format, &pfd))
        return conf::exp::unexpected(conf::fmt::format("Failed to set pixel format: {}", getLastErrorMessage()));
    return {};
}

auto createGLContext(HDC hdc) -> WGLExpected<detail::GLContext>
{
    if (auto const hglrc = wglCreateContext(hdc); !hglrc)
        return conf::exp::unexpected(conf::fmt::format("Failed to create OpenGL context: {}", getLastErrorMessage()));
    else
        return detail::GLContext(hglrc, {[](HGLRC const rc) { wglDeleteContext(rc); }});
}

} // namespace

auto Context::create(HWND const window, PIXELFORMATDESCRIPTOR const& pfd) -> Expected
{
    auto dcResult = createDC(window);
    if (!dcResult)
    {
        return conf::exp::unexpected(std::move(dcResult).error());
    }

    if (::GetPixelFormat(dcResult.value().get()) == 0)
    {
        auto pixelFormatResult =
            choosePixelFormat(dcResult.value().get(), pfd).and_then([hdc = dcResult.value().get()](int const format) { return setPixelFormat(hdc, format); });
        if (!pixelFormatResult)
        {
            return conf::exp::unexpected(std::move(pixelFormatResult).error());
        }
    }

    auto glResult = createGLContext(dcResult.value().get());
    if (!glResult)
    {
        return conf::exp::unexpected(std::move(glResult).error());
    }

    auto const resolveProcAddress = [](char const* const name) -> glbinding::ProcAddress
    {
        if (auto const proc = wglGetProcAddress(name); proc != nullptr)
        {
            auto const addr = reinterpret_cast<std::uintptr_t>(proc);
            if (addr > 3u && addr != static_cast<std::uintptr_t>(-1))
            {
                return conf::bit::bit_cast<glbinding::ProcAddress>(proc);
            }
        }
        static HMODULE const opengl32 = GetModuleHandleA("opengl32.dll");
        return opengl32 ? conf::bit::bit_cast<glbinding::ProcAddress>(GetProcAddress(opengl32, name)) : nullptr;
    };
    glbinding::initialize(resolveProcAddress, false);

    return Context(window, std::move(dcResult).value(), std::move(glResult).value());
}

Context::Context(HWND const window, DeviceContext&& hdc, GLContext&& hglrc) noexcept
    : mOwningWindow(window)
    , mDeviceContext(std::move(hdc))
    , mGLContext(std::move(hglrc))
{}

Context::Context()
    : mDeviceContext(wglGetCurrentDC(), {[](HDC) {}})
    , mGLContext(wglGetCurrentContext(), {[](HGLRC) {}})
{}

Context& Context::operator=(Context&& rhs) noexcept
{
    if (this != &rhs)
    {
        // Delete the old OpenGL context before releasing its device context.
        mGLContext.reset();
        mDeviceContext.reset();
        mOwningWindow = std::exchange(rhs.mOwningWindow, std::nullopt);
        mDeviceContext = std::move(rhs.mDeviceContext);
        mGLContext = std::move(rhs.mGLContext);
    }
    return *this;
}

Context::Expected Context::enable()
{
    Context currenContext{};
    if (!wglMakeCurrent(mDeviceContext.get(), mGLContext.get()))
    {
        return conf::exp::unexpected(conf::fmt::format("Failed to make OpenGL context current: {}", getLastErrorMessage()));
    }
    return currenContext;
}

void Context::disable()
{
    MORPHEUS_WGL_VERIFY(wglMakeCurrent(nullptr, nullptr));
}

void Context::detachDrawable() noexcept
{
    bool const isCurrentContext = mGLContext && ::wglGetCurrentContext() == mGLContext.get();
    if (isCurrentContext)
    {
        (void)::wglMakeCurrent(nullptr, nullptr);
    }
    mGLContext.reset();
    mDeviceContext.reset();
    mOwningWindow.reset();
}

} // namespace morpheus::gfx::gl4::wgl
