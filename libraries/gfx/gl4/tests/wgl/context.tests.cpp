#include <morpheus/gfx/gl4/wgl/context.hpp>
#include <morpheus/gfx/platform/win32/render_window.hpp>

#include <catch2/catch_all.hpp>

#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace morpheus::gfx::gl4::wgl
{

namespace
{

auto defaultPixelFormatDescriptor() noexcept -> ::PIXELFORMATDESCRIPTOR
{
    return ::PIXELFORMATDESCRIPTOR{.nSize = sizeof(PIXELFORMATDESCRIPTOR),
                                   .nVersion = 1,
                                   .dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER | PFD_GENERIC_ACCELERATED,
                                   .iPixelType = PFD_TYPE_RGBA,
                                   .cColorBits = 24,
                                   .cAlphaBits = 8,
                                   .cDepthBits = 24,
                                   .cStencilBits = 8,
                                   .iLayerType = PFD_MAIN_PLANE};
}

auto hiddenWindowConfig(std::string name) -> win32::RenderWindow::Config
{
    win32::RenderWindow::Config config{};
    config.windowName = std::move(name);
    config.visible = false;
    return config;
}

} // namespace

TEST_CASE("Create a WGL Context", "[morpheus.gfx.gl4.wgl.context]")
{
    GIVEN("A new constructed wgl context")
    {
        auto const pxlFmtDescriptor = defaultPixelFormatDescriptor();
        auto window = win32::RenderWindow::create();
        REQUIRE(window);
        auto context = Context::create(window.value().getHandle(), pxlFmtDescriptor);
        REQUIRE(context);

        wglMakeCurrent(nullptr, nullptr);
        auto const globalDC = wglGetCurrentDC();
        auto const globalGL = wglGetCurrentContext();

        WHEN("enabling the context")
        {
            auto globalContext = context.value().enable();
            REQUIRE(globalContext);

            THEN("expect the context to be set as active and the global context for the thread to be returned")
            {
                REQUIRE(context.value().getDC() == wglGetCurrentDC());
                REQUIRE(context.value().getGL() == wglGetCurrentContext());
                REQUIRE(globalContext.value().getDC() == globalDC);
                REQUIRE(globalContext.value().getGL() == globalGL);

                AND_WHEN("disabling the context")
                {
                    context.value().disable();

                    THEN("expect the global context to be restored")
                    {
                        REQUIRE(wglGetCurrentDC() == globalDC);
                        REQUIRE(wglGetCurrentContext() == globalGL);
                    }
                }
            }
        }
    }
}

class ContextTestFixture
{
protected:
    static auto createContext(HWND const window, detail::DeviceContext&& hdc, detail::GLContext&& hglrc) noexcept -> Context
    {
        return Context(window, std::move(hdc), std::move(hglrc));
    }
};

TEST_CASE_METHOD(ContextTestFixture, "WGL Context move assignment releases GL context before device context", "[morpheus.gfx.gl4.wgl.context]")
{
    STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<Context>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<Context>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<Context>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<Context>);

    int windowTag1 = 0;
    int windowTag2 = 0;
    int dcTag1 = 0;
    int dcTag2 = 0;
    int glTag1 = 0;
    int glTag2 = 0;

    auto const window1 = static_cast<HWND>(static_cast<void*>(&windowTag1));
    auto const window2 = static_cast<HWND>(static_cast<void*>(&windowTag2));
    auto const dc1 = static_cast<HDC>(static_cast<void*>(&dcTag1));
    auto const dc2 = static_cast<HDC>(static_cast<void*>(&dcTag2));
    auto const gl1 = static_cast<HGLRC>(static_cast<void*>(&glTag1));
    auto const gl2 = static_cast<HGLRC>(static_cast<void*>(&glTag2));

    std::vector<std::string> releaseOrder;
    std::vector<void const*> releasedHandles;

    auto makeTrackedContext = [&releaseOrder, &releasedHandles](HWND const window, HDC const dc, HGLRC const gl, std::string const& label)
    {
        detail::DeviceContext deviceContext(dc,
                                            {[&releaseOrder, &releasedHandles, label](HDC const releasedDc)
                                             {
                                                 releaseOrder.push_back("dc:" + label);
                                                 releasedHandles.push_back(releasedDc);
                                             }});
        detail::GLContext glContext(gl,
                                    {[&releaseOrder, &releasedHandles, label](HGLRC const releasedGl)
                                     {
                                         releaseOrder.push_back("gl:" + label);
                                         releasedHandles.push_back(releasedGl);
                                     }});
        return createContext(window, std::move(deviceContext), std::move(glContext));
    };

    SECTION("Move assignment destroys target GL context before releasing target device context")
    {
        {
            auto target = makeTrackedContext(window1, dc1, gl1, "first");
            {
                auto source = makeTrackedContext(window2, dc2, gl2, "second");

                target = std::move(source);

                REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "dc:first"});
                REQUIRE(releasedHandles == std::vector<void const*>{gl1, dc1});
                REQUIRE(target.getDC() == dc2);
                REQUIRE(target.getGL() == gl2);
                REQUIRE(source.getDC() == nullptr);
                REQUIRE(source.getGL() == nullptr);
            }

            // Destroying the moved-from source must not release the transferred handles.
            REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "dc:first"});
            REQUIRE(releasedHandles == std::vector<void const*>{gl1, dc1});
        }

        // Destroying target releases the transferred GL context before its device context.
        REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "dc:first", "gl:second", "dc:second"});
        REQUIRE(releasedHandles == std::vector<void const*>{gl1, dc1, gl2, dc2});
    }

    SECTION("Self-move assignment is a safe no-op")
    {
        {
            auto context = makeTrackedContext(window1, dc1, gl1, "first");
            auto& selfRef = context;
            context = std::move(selfRef);

            REQUIRE(releaseOrder.empty());
            REQUIRE(releasedHandles.empty());
            REQUIRE(context.getDC() == dc1);
            REQUIRE(context.getGL() == gl1);
        }

        REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "dc:first"});
        REQUIRE(releasedHandles == std::vector<void const*>{gl1, dc1});
    }
}

TEST_CASE("WGL Context move semantics and ownership transfer", "[morpheus.gfx.gl4.wgl.context]")
{
    auto const pxlFmtDescriptor = defaultPixelFormatDescriptor();
    wglMakeCurrent(nullptr, nullptr);

    SECTION("Move construction transfers ownership")
    {
        auto window = win32::RenderWindow::create(hiddenWindowConfig("WGL Move Construct Window"));
        REQUIRE(window);
        auto original = Context::create(window.value().getHandle(), pxlFmtDescriptor);
        REQUIRE(original);

        auto const dcHandle = original.value().getDC();
        auto const glHandle = original.value().getGL();
        REQUIRE(dcHandle != nullptr);
        REQUIRE(glHandle != nullptr);

        Context moved{std::move(original.value())};
        REQUIRE(moved.getDC() == dcHandle);
        REQUIRE(moved.getGL() == glHandle);
        REQUIRE(original.value().getDC() == nullptr);
        REQUIRE(original.value().getGL() == nullptr);

        auto prev = moved.enable();
        REQUIRE(prev);
        REQUIRE(wglGetCurrentDC() == dcHandle);
        REQUIRE(wglGetCurrentContext() == glHandle);

        moved.disable();
        REQUIRE(wglGetCurrentDC() == nullptr);
        REQUIRE(wglGetCurrentContext() == nullptr);
    }

    SECTION("Self-move assignment preserves a live context")
    {
        auto window = win32::RenderWindow::create(hiddenWindowConfig("WGL Self Move Window"));
        REQUIRE(window);
        auto context = Context::create(window.value().getHandle(), pxlFmtDescriptor);
        REQUIRE(context);

        auto const dcHandle = context.value().getDC();
        auto const glHandle = context.value().getGL();

        auto& selfRef = context.value();
        context.value() = std::move(selfRef);

        REQUIRE(context.value().getDC() == dcHandle);
        REQUIRE(context.value().getGL() == glHandle);

        auto prev = context.value().enable();
        REQUIRE(prev);
        REQUIRE(wglGetCurrentDC() == dcHandle);
        REQUIRE(wglGetCurrentContext() == glHandle);

        context.value().disable();
        REQUIRE(wglGetCurrentDC() == nullptr);
        REQUIRE(wglGetCurrentContext() == nullptr);
    }

    SECTION("Move assignment replaces an active context and transfers ownership from another window")
    {
        auto firstWindow = win32::RenderWindow::create(hiddenWindowConfig("WGL Move Assign First Window"));
        auto secondWindow = win32::RenderWindow::create(hiddenWindowConfig("WGL Move Assign Second Window"));
        REQUIRE(firstWindow);
        REQUIRE(secondWindow);

        auto first = Context::create(firstWindow.value().getHandle(), pxlFmtDescriptor);
        REQUIRE(first);
        auto const firstDC = first.value().getDC();
        auto const firstGL = first.value().getGL();
        REQUIRE(firstDC != nullptr);
        REQUIRE(firstGL != nullptr);

        auto prev = first.value().enable();
        REQUIRE(prev);
        REQUIRE(wglGetCurrentDC() == firstDC);
        REQUIRE(wglGetCurrentContext() == firstGL);

        HDC secondDC = nullptr;
        HGLRC secondGL = nullptr;
        {
            auto second = Context::create(secondWindow.value().getHandle(), pxlFmtDescriptor);
            REQUIRE(second);
            secondDC = second.value().getDC();
            secondGL = second.value().getGL();
            REQUIRE(secondDC != nullptr);
            REQUIRE(secondGL != nullptr);
            REQUIRE(secondGL != firstGL);

            first.value() = std::move(second.value());

            REQUIRE(first.value().getDC() == secondDC);
            REQUIRE(first.value().getGL() == secondGL);
            REQUIRE(second.value().getDC() == nullptr);
            REQUIRE(second.value().getGL() == nullptr);
            REQUIRE(wglGetCurrentContext() == nullptr);
            REQUIRE(wglGetCurrentDC() == nullptr);
        }

        // The moved-from context has been destroyed; first must still own and activate the second context.
        auto activated = first.value().enable();
        REQUIRE(activated);
        REQUIRE(wglGetCurrentDC() == secondDC);
        REQUIRE(wglGetCurrentContext() == secondGL);

        first.value().disable();
        REQUIRE(wglGetCurrentDC() == nullptr);
        REQUIRE(wglGetCurrentContext() == nullptr);
    }

    SECTION("Move assignment replaces a context created for the same window")
    {
        auto window = win32::RenderWindow::create(hiddenWindowConfig("WGL Move Assign Same Window"));
        REQUIRE(window);

        auto first = Context::create(window.value().getHandle(), pxlFmtDescriptor);
        REQUIRE(first);
        auto second = Context::create(window.value().getHandle(), pxlFmtDescriptor);
        REQUIRE(second);

        auto const secondDC = second.value().getDC();
        auto const secondGL = second.value().getGL();
        REQUIRE(secondDC != nullptr);
        REQUIRE(secondGL != nullptr);
        REQUIRE(secondGL != first.value().getGL());

        first.value() = std::move(second.value());

        REQUIRE(first.value().getDC() == secondDC);
        REQUIRE(first.value().getGL() == secondGL);
        REQUIRE(second.value().getDC() == nullptr);
        REQUIRE(second.value().getGL() == nullptr);

        auto prev = first.value().enable();
        REQUIRE(prev);
        REQUIRE(wglGetCurrentDC() == secondDC);
        REQUIRE(wglGetCurrentContext() == secondGL);

        first.value().disable();
        REQUIRE(wglGetCurrentDC() == nullptr);
        REQUIRE(wglGetCurrentContext() == nullptr);
    }

    SECTION("Move assignment between default-constructed and owning contexts")
    {
        Context target{};
        Context empty{};
        REQUIRE(target.getDC() == nullptr);
        REQUIRE(target.getGL() == nullptr);

        auto window = win32::RenderWindow::create(hiddenWindowConfig("WGL Default Move Assign Window"));
        REQUIRE(window);
        auto created = Context::create(window.value().getHandle(), pxlFmtDescriptor);
        REQUIRE(created);

        auto const dcHandle = created.value().getDC();
        auto const glHandle = created.value().getGL();

        target = std::move(created.value());
        REQUIRE(target.getDC() == dcHandle);
        REQUIRE(target.getGL() == glHandle);
        REQUIRE(created.value().getDC() == nullptr);
        REQUIRE(created.value().getGL() == nullptr);

        auto prev = target.enable();
        REQUIRE(prev);
        REQUIRE(wglGetCurrentDC() == dcHandle);
        REQUIRE(wglGetCurrentContext() == glHandle);

        // Overwriting an active owning context with an empty context releases it and clears current state.
        target = std::move(empty);
        REQUIRE(target.getDC() == nullptr);
        REQUIRE(target.getGL() == nullptr);
        REQUIRE(wglGetCurrentContext() == nullptr);
        REQUIRE(wglGetCurrentDC() == nullptr);
    }
}

} // namespace morpheus::gfx::gl4::wgl
