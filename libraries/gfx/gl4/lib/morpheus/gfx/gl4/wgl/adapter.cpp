#include <morpheus/gfx/gl4/prerequisites.hpp>
#include <morpheus/gfx/gl4/wgl/adapter.hpp>
#include <morpheus/gfx/gl4/wgl/context.hpp>
#include <morpheus/gfx/gl4/wgl/verify.hpp>

#include <cstdint>
#include <optional>
#include <regex>
#include <sstream>

// https://stackoverflow.com/questions/16823372/forcing-machine-to-use-dedicated-graphics-card
#ifdef _WIN32
    #include <windows.h>
// extern "C" __declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;
// extern "C" __declspec(dllexport) DWORD AmdPowerXpressRequestHighPerformance = 0x00000001;
#endif

namespace morpheus::gfx::gl4::wgl
{

static constexpr std::string_view vendorAMD = "PCI\\VEN_1002&";
static constexpr std::string_view vendorNvidia = "PCI\\VEN_10DE&";
static constexpr std::string_view vendorIntel = "PCI\\VEN_8086&";

namespace
{

auto getModuleHandle()
{
    HINSTANCE hinst = nullptr;
    static const TCHAR findAddressFrom = TCHAR();
    auto const result = GetModuleHandleEx(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, &findAddressFrom, &hinst);
    MORPHEUS_WGL_VERIFY(result);
    return hinst;
}

auto pciIdFromDeviceId(std::string_view const deviceId) -> std::optional<std::uint32_t>
{
    constexpr std::string_view prefix = "VEN_";
    auto const pos = deviceId.find(prefix);
    if (pos == std::string_view::npos || pos + prefix.size() + 4 > deviceId.size())
    {
        return std::nullopt;
    }

    auto const pciIdStr = deviceId.substr(pos + prefix.size(), 4);
    std::uint32_t pciId = 0;
    std::stringstream ss;
    ss << std::hex << pciIdStr;
    if (!(ss >> pciId))
    {
        return std::nullopt;
    }
    return pciId;
}

auto vendorFromDeviceId(std::string_view const deviceId) -> Vendor
{
    auto const pciId = pciIdFromDeviceId(deviceId);
    if (!pciId)
    {
        return Vendor::Unknown;
    }
    return vendorFromPciId(*pciId).value_or(Vendor::Unknown);
}

auto glGetStringView(GLenum name) -> std::string_view
{
    GLubyte const* str = glGetString(name);
    return str ? std::string_view(reinterpret_cast<char const*>(str)) : std::string_view{};
}

} // namespace

LRESULT CALLBACK dummyWndProc(HWND hwnd, UINT umsg, WPARAM wp, LPARAM lp)
{
    return DefWindowProc(hwnd, umsg, wp, lp);
}

auto enumerateAdapters() -> concurrency::Generator<Adapter>
{
    HINSTANCE const hinst = getModuleHandle();

    LPCSTR const dummyText = "WglDummyWindow";
    WNDCLASS dummyClass = {.style = CS_OWNDC, .lpfnWndProc = dummyWndProc, .hInstance = hinst, .lpszClassName = dummyText};
    RegisterClass(&dummyClass);

    struct WindowGuard
    {
        HWND hwnd = nullptr;
        ~WindowGuard()
        {
            if (hwnd != nullptr)
            {
                DestroyWindow(hwnd);
            }
        }
    };

    WindowGuard const dummyWindow{CreateWindow(dummyText, dummyText, WS_POPUP | WS_CLIPCHILDREN, 0, 0, 32, 32, 0, 0, hinst, 0)};
    if (dummyWindow.hwnd == nullptr)
    {
        co_return;
    }

    PIXELFORMATDESCRIPTOR pfd = {
        .nSize = sizeof(PIXELFORMATDESCRIPTOR),
        .nVersion = 1,
        .dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER,
        .iPixelType = PFD_TYPE_RGBA, // The kind of framebuffer. RGBA or palette.
        .cColorBits = 32,            // Colour depth of the framebuffer.
        .cDepthBits = 24,            // Number of bits for the depthbuffer
        .cStencilBits = 8,           // Number of bits for the stencilbuffer
        .cAuxBuffers = 0,            // Number of Aux buffers in the framebuffer.
        .iLayerType = PFD_MAIN_PLANE,
    };

    auto context = Context::create(dummyWindow.hwnd, pfd);
    if (!context)
    {
        co_return;
    }

    auto oldContext = context.value().enable();
    if (!oldContext)
    {
        co_return;
    }

    [[maybe_unused]] std::string_view const vendor = glGetStringView(GL_VENDOR);
    [[maybe_unused]] std::string_view const renderer = glGetStringView(GL_RENDERER);
    [[maybe_unused]] std::string_view const version = glGetStringView(GL_VERSION);

    (void)oldContext.value().enable();

    for (DWORD dwCurrentDevice = 0;; ++dwCurrentDevice)
    {
        auto displayDevice = DISPLAY_DEVICE{.cb = sizeof(DISPLAY_DEVICE)};
        if (!EnumDisplayDevices(NULL, dwCurrentDevice, &displayDevice, 0))
        {
            break;
        }

        // If the device is attached to the desktop, i.e. a graphics card
        if (displayDevice.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)
        {
            co_yield Adapter(displayDevice.DeviceName, displayDevice.DeviceString, vendorFromDeviceId(displayDevice.DeviceID));
        }
    }
}

} // namespace morpheus::gfx::gl4::wgl
