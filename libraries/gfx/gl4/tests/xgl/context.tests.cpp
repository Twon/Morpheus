
#include <morpheus/gfx/gl4/xgl/context.hpp>
#include <morpheus/gfx/gl4/xgl/detail/context.hpp>
#include <morpheus/gfx/gl4/xgl/verify.hpp>
#include <morpheus/gfx/platform/x11/render_window.hpp>

#include <catch2/catch_all.hpp>
#include <fn/optional.hpp>

#include <array>
#include <cstdlib>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <GL/glx.h>

namespace morpheus::gfx::gl4::xgl
{

namespace
{

[[nodiscard]] auto hasDisplay() noexcept -> bool
{
    char const* const displayEnv = std::getenv("DISPLAY");
    return displayEnv != nullptr && displayEnv[0] != '\0';
}

auto clearCurrentGlxContext() noexcept -> void
{
    if (::Display* const currentDisplay = glXGetCurrentDisplay(); currentDisplay != nullptr)
    {
        glXMakeContextCurrent(currentDisplay, None, None, nullptr);
    }
}

[[nodiscard]] auto defaultWindowAttributes() noexcept -> std::array<Context::PixelFormatAttribute, 21>
{
    return {
        GLX_X_RENDERABLE,
        True,
        GLX_DRAWABLE_TYPE,
        GLX_WINDOW_BIT,
        GLX_RENDER_TYPE,
        GLX_RGBA_BIT,
        GLX_X_VISUAL_TYPE,
        GLX_TRUE_COLOR,
        GLX_RED_SIZE,
        8,
        GLX_GREEN_SIZE,
        8,
        GLX_BLUE_SIZE,
        8,
        GLX_DEPTH_SIZE,
        24,
        GLX_STENCIL_SIZE,
        8,
        GLX_DOUBLEBUFFER,
        True,
        None,
    };
}

[[nodiscard]] auto defaultPbufferAttributes() noexcept -> std::array<Context::PixelFormatAttribute, 15>
{
    return {
        GLX_DRAWABLE_TYPE,
        GLX_PBUFFER_BIT,
        GLX_RENDER_TYPE,
        GLX_RGBA_BIT,
        GLX_RED_SIZE,
        8,
        GLX_GREEN_SIZE,
        8,
        GLX_BLUE_SIZE,
        8,
        GLX_DEPTH_SIZE,
        24,
        GLX_STENCIL_SIZE,
        8,
        None,
    };
}

[[nodiscard]] auto hiddenWindowConfig(std::string name) -> gfx::x11::RenderWindow::Config
{
    gfx::x11::RenderWindow::Config config{};
    config.windowName = std::move(name);
    config.visible = false;
    return config;
}

} // namespace

class ContextTestFixture
{
protected:
    static auto createContext(fn::optional<Context::WindowHandle> const window,
                              Context::DisplayHandle const display,
                              Context::DrawableHandle const drawable,
                              Context::FBConfigHandle const fbConfig,
                              int const screen,
                              detail::DisplayResource&& ownedDisplay,
                              detail::PbufferResource&& ownedPbuffer,
                              detail::GLContextResource&& glContext) noexcept -> Context
    {
        return Context(window, display, drawable, fbConfig, screen, std::move(ownedDisplay), std::move(ownedPbuffer), std::move(glContext));
    }
};

TEST_CASE("XGL helper utilities validate extensions, attributes, and error messages", "[morpheus.gfx.gl4.xgl.context]")
{
    SECTION("Extension string matching requires exact space-delimited tokens")
    {
        constexpr std::string_view kExtensions = "GLX_ARB_create_context_profile GLX_EXT_swap_control  GLX_MESA_swap_control";

        STATIC_REQUIRE(detail::hasExtension(kExtensions, "GLX_ARB_create_context_profile"));
        STATIC_REQUIRE(detail::hasExtension(kExtensions, "GLX_EXT_swap_control"));
        STATIC_REQUIRE(detail::hasExtension(kExtensions, "GLX_MESA_swap_control"));
        STATIC_REQUIRE_FALSE(detail::hasExtension(kExtensions, "GLX_ARB_create_context"));
        STATIC_REQUIRE_FALSE(detail::hasExtension(kExtensions, "GLX_EXT_swap_control_tear"));
        STATIC_REQUIRE_FALSE(detail::hasExtension(kExtensions, ""));
        STATIC_REQUIRE_FALSE(detail::hasExtension(kExtensions, "GLX_EXT_swap_control GLX_MESA_swap_control"));
        STATIC_REQUIRE_FALSE(detail::hasExtension("", "GLX_ARB_create_context"));
        STATIC_REQUIRE_FALSE(detail::hasExtension("   ", "GLX_ARB_create_context"));

        // Runtime checks ensure coverage of all branches in detail::hasExtension.
        std::string const runtimeExtensions = "  GLX_ARB_create_context_profile  GLX_EXT_swap_control  ";
        std::string const noTrailingSpace = "GLX_ARB_create_context_profile";
        std::string const trailingSpaces = "   ";
        std::string const emptyStr;
        REQUIRE(detail::hasExtension(runtimeExtensions, "GLX_ARB_create_context_profile"));
        REQUIRE(detail::hasExtension(runtimeExtensions, "GLX_EXT_swap_control"));
        REQUIRE_FALSE(detail::hasExtension(runtimeExtensions, "GLX_ARB_create_context"));
        REQUIRE_FALSE(detail::hasExtension(noTrailingSpace, "GLX_EXT_swap_control"));
        REQUIRE_FALSE(detail::hasExtension(runtimeExtensions, emptyStr));
        REQUIRE_FALSE(detail::hasExtension(runtimeExtensions, "GLX_EXT_swap_control GLX_MESA_swap_control"));
        REQUIRE_FALSE(detail::hasExtension(trailingSpaces, "GLX_EXT_swap_control"));
        REQUIRE_FALSE(detail::hasExtension(emptyStr, "GLX_EXT_swap_control"));
    }

    SECTION("FBConfig attribute normalisation handles terminated, unterminated, and invalid lists")
    {
        auto const emptyResult = detail::normaliseFBConfigAttributes({});
        REQUIRE_FALSE(emptyResult);

        std::array<int, 1> const onlyNone{None};
        auto const onlyNoneResult = detail::normaliseFBConfigAttributes(onlyNone);
        REQUIRE_FALSE(onlyNoneResult);

        std::array<int, 3> const oddUnterminated{GLX_RED_SIZE, 8, GLX_GREEN_SIZE};
        auto const oddResult = detail::normaliseFBConfigAttributes(oddUnterminated);
        REQUIRE_FALSE(oddResult);

        std::array<int, 5> const terminated{GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, None};
        auto const terminatedResult = detail::normaliseFBConfigAttributes(terminated);
        REQUIRE(terminatedResult);
        REQUIRE(terminatedResult.value() == std::vector<int>{GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, None});

        std::array<int, 4> const unterminated{GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8};
        auto const unterminatedResult = detail::normaliseFBConfigAttributes(unterminated);
        REQUIRE(unterminatedResult);
        REQUIRE(unterminatedResult.value() == std::vector<int>{GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, None});

        // A trailing 0 in an even-length list is a key's value (e.g. GLX_ALPHA_SIZE = 0), not a None terminator.
        std::array<int, 4> const trailingZeroValue{GLX_RED_SIZE, 8, GLX_ALPHA_SIZE, 0};
        auto const trailingZeroResult = detail::normaliseFBConfigAttributes(trailingZeroValue);
        REQUIRE(trailingZeroResult);
        REQUIRE(trailingZeroResult.value() == std::vector<int>{GLX_RED_SIZE, 8, GLX_ALPHA_SIZE, 0, None});

        // Early None in a key position before the end of the list must be rejected so trailing attributes are not silently ignored.
        std::array<int, 6> const earlyNoneEven{GLX_RED_SIZE, 8, None, 0, GLX_GREEN_SIZE, 8};
        REQUIRE_FALSE(detail::normaliseFBConfigAttributes(earlyNoneEven));

        std::array<int, 5> const earlyNoneOdd{GLX_RED_SIZE, 8, None, 0, None};
        REQUIRE_FALSE(detail::normaliseFBConfigAttributes(earlyNoneOdd));

        std::array<int, 3> const leadingNone{None, 8, None};
        REQUIRE_FALSE(detail::normaliseFBConfigAttributes(leadingNone));
    }

    SECTION("Request serial comparison and legacy context eligibility work as expected")
    {
        STATIC_REQUIRE(detail::isSerialAtOrAfter(10ul, 10ul));
        STATIC_REQUIRE(detail::isSerialAtOrAfter(11ul, 10ul));
        STATIC_REQUIRE_FALSE(detail::isSerialAtOrAfter(9ul, 10ul));
        // Unsigned wrap-around: 0 is immediately after ULONG_MAX.
        STATIC_REQUIRE(detail::isSerialAtOrAfter(0ul, ~0ul));
        STATIC_REQUIRE_FALSE(detail::isSerialAtOrAfter(~0ul, 0ul));
        REQUIRE(detail::isSerialAtOrAfter(10ul, 10ul));
        REQUIRE_FALSE(detail::isSerialAtOrAfter(9ul, 10ul));

        STATIC_REQUIRE_FALSE(detail::canUseLegacyContextCreation(Context::Attributes{}));
        STATIC_REQUIRE_FALSE(detail::canUseLegacyContextCreation(Context::Attributes{.majorVersion = 3, .minorVersion = 0}));
        STATIC_REQUIRE_FALSE(detail::canUseLegacyContextCreation(Context::Attributes{.majorVersion = 2, .minorVersion = 2}));
        STATIC_REQUIRE_FALSE(detail::canUseLegacyContextCreation(Context::Attributes{.majorVersion = 2, .minorVersion = 1}));
        STATIC_REQUIRE_FALSE(detail::canUseLegacyContextCreation(Context::Attributes{.majorVersion = 1, .minorVersion = 1}));
        STATIC_REQUIRE_FALSE(detail::canUseLegacyContextCreation(Context::Attributes{.majorVersion = 1, .minorVersion = 0, .debug = true}));
        STATIC_REQUIRE_FALSE(detail::canUseLegacyContextCreation(Context::Attributes{.majorVersion = 1, .minorVersion = 0, .forwardCompatible = true}));
        STATIC_REQUIRE(detail::canUseLegacyContextCreation(Context::Attributes{.majorVersion = 1, .minorVersion = 0}));

        Context::Attributes const defaultAttrs{};
        Context::Attributes const gl10Attrs{.majorVersion = 1, .minorVersion = 0};
        Context::Attributes const gl21Attrs{.majorVersion = 2, .minorVersion = 1};
        Context::Attributes const gl10DebugAttrs{.majorVersion = 1, .minorVersion = 0, .debug = true};
        Context::Attributes const gl10FwdAttrs{.majorVersion = 1, .minorVersion = 0, .forwardCompatible = true};
        REQUIRE_FALSE(detail::canUseLegacyContextCreation(defaultAttrs));
        REQUIRE_FALSE(detail::canUseLegacyContextCreation(gl21Attrs));
        REQUIRE_FALSE(detail::canUseLegacyContextCreation(gl10DebugAttrs));
        REQUIRE_FALSE(detail::canUseLegacyContextCreation(gl10FwdAttrs));
        REQUIRE(detail::canUseLegacyContextCreation(gl10Attrs));
    }

    SECTION("Context attribute builder emits expected GLX_ARB_create_context tokens and rejects invalid versions")
    {
        auto const defaultCore = detail::buildContextAttributes(Context::Attributes{}, true);
        REQUIRE(defaultCore);
        REQUIRE(defaultCore.value() == std::vector<int>{detail::kContextMajorVersionArb,
                                                        4,
                                                        detail::kContextMinorVersionArb,
                                                        0,
                                                        detail::kContextProfileMaskArb,
                                                        detail::kContextCoreProfileBitArb,
                                                        None});

        Context::Attributes const compatDebug{
            .majorVersion = 4,
            .minorVersion = 5,
            .profile = Context::Profile::Compatibility,
            .forwardCompatible = true,
            .debug = true,
        };
        auto const compatResult = detail::buildContextAttributes(compatDebug, true);
        REQUIRE(compatResult);
        REQUIRE(compatResult.value() == std::vector<int>{detail::kContextMajorVersionArb,
                                                         4,
                                                         detail::kContextMinorVersionArb,
                                                         5,
                                                         detail::kContextProfileMaskArb,
                                                         detail::kContextCompatibilityProfileBitArb,
                                                         detail::kContextFlagsArb,
                                                         detail::kContextForwardCompatibleBitArb | detail::kContextDebugBitArb,
                                                         None});

        auto const noProfileSupport = detail::buildContextAttributes(Context::Attributes{}, false);
        REQUIRE(noProfileSupport);
        REQUIRE(noProfileSupport.value() == std::vector<int>{detail::kContextMajorVersionArb, 4, detail::kContextMinorVersionArb, 0, None});

        auto const gl31 = detail::buildContextAttributes(Context::Attributes{.majorVersion = 3, .minorVersion = 1}, true);
        REQUIRE(gl31);
        REQUIRE(gl31.value() == std::vector<int>{detail::kContextMajorVersionArb, 3, detail::kContextMinorVersionArb, 1, None});

        REQUIRE_FALSE(detail::buildContextAttributes(Context::Attributes{.majorVersion = 0, .minorVersion = 0}, true));
        REQUIRE_FALSE(detail::buildContextAttributes(Context::Attributes{.majorVersion = 4, .minorVersion = -1}, true));
        REQUIRE_FALSE(detail::buildContextAttributes(Context::Attributes{.majorVersion = 2, .minorVersion = 1, .forwardCompatible = true}, true));
    }

    SECTION("GLX error code formatting covers known and unknown error codes")
    {
        REQUIRE(getErrorMessage(GLX_BAD_SCREEN) == "GLX_BAD_SCREEN");
        REQUIRE(getErrorMessage(GLX_BAD_ATTRIBUTE) == "GLX_BAD_ATTRIBUTE");
        REQUIRE(getErrorMessage(GLX_NO_EXTENSION) == "GLX_NO_EXTENSION");
        REQUIRE(getErrorMessage(GLX_BAD_VISUAL) == "GLX_BAD_VISUAL");
        REQUIRE(getErrorMessage(GLX_BAD_CONTEXT) == "GLX_BAD_CONTEXT");
        REQUIRE(getErrorMessage(GLX_BAD_VALUE) == "GLX_BAD_VALUE");
        REQUIRE(getErrorMessage(GLX_BAD_ENUM) == "GLX_BAD_ENUM");
        REQUIRE_FALSE(getErrorMessage(999).empty());
    }
}

TEST_CASE_METHOD(ContextTestFixture, "XGL Context move semantics release resources in reverse dependency order", "[morpheus.gfx.gl4.xgl.context]")
{
    STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<Context>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<Context>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<Context>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<Context>);
    STATIC_REQUIRE(std::is_nothrow_destructible_v<Context>);

    int displayTag1 = 0;
    int displayTag2 = 0;
    int fbConfigTag1 = 0;
    int fbConfigTag2 = 0;
    int glTag1 = 0;
    int glTag2 = 0;

    // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast)
    auto const display1 = reinterpret_cast<Context::DisplayHandle>(&displayTag1);
    auto const display2 = reinterpret_cast<Context::DisplayHandle>(&displayTag2);
    auto const fbConfig1 = reinterpret_cast<Context::FBConfigHandle>(&fbConfigTag1);
    auto const fbConfig2 = reinterpret_cast<Context::FBConfigHandle>(&fbConfigTag2);
    auto const gl1 = reinterpret_cast<Context::GLContextHandle>(&glTag1);
    auto const gl2 = reinterpret_cast<Context::GLContextHandle>(&glTag2);
    // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)

    constexpr Context::PbufferHandle pbuffer1 = 101ul;
    constexpr Context::PbufferHandle pbuffer2 = 202ul;

    std::vector<std::string> releaseOrder;

    auto makeTrackedContext = [&releaseOrder](Context::DisplayHandle const display,
                                              Context::PbufferHandle const pbuffer,
                                              Context::FBConfigHandle const fbConfig,
                                              Context::GLContextHandle const gl,
                                              std::string const& label)
    {
        detail::DisplayResource displayResource(display,
                                                [&releaseOrder, label, display](Context::DisplayHandle const released)
                                                {
                                                    REQUIRE(released == display);
                                                    releaseOrder.push_back("display:" + label);
                                                });
        detail::PbufferResource pbufferResource(pbuffer,
                                                [&releaseOrder, label, pbuffer](Context::PbufferHandle const released)
                                                {
                                                    REQUIRE(released == pbuffer);
                                                    releaseOrder.push_back("pbuffer:" + label);
                                                });
        detail::GLContextResource glResource(gl,
                                             [&releaseOrder, label, gl](Context::GLContextHandle const released)
                                             {
                                                 REQUIRE(released == gl);
                                                 releaseOrder.push_back("gl:" + label);
                                             });
        return createContext(std::nullopt, display, pbuffer, fbConfig, 0, std::move(displayResource), std::move(pbufferResource), std::move(glResource));
    };

    SECTION("Move construction transfers ownership and zeroes the moved-from source")
    {
        {
            auto source = makeTrackedContext(display1, pbuffer1, fbConfig1, gl1, "first");
            Context moved(std::move(source));

            REQUIRE(moved.getDisplay() == display1);
            REQUIRE(moved.getDrawable() == pbuffer1);
            REQUIRE(moved.getPbuffer() == pbuffer1);
            REQUIRE(moved.getFBConfig() == fbConfig1);
            REQUIRE(moved.getGL() == gl1);
            REQUIRE_FALSE(moved.getWindow().has_value());

            REQUIRE(source.getDisplay() == nullptr);
            REQUIRE(source.getDrawable() == 0ul);
            REQUIRE(source.getPbuffer() == 0ul);
            REQUIRE(source.getFBConfig() == nullptr);
            REQUIRE(source.getGL() == nullptr);
            REQUIRE_FALSE(source.getWindow().has_value());
            REQUIRE(releaseOrder.empty());
        }

        REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "pbuffer:first", "display:first"});
    }

    SECTION("Move assignment destroys target GL context before pbuffer and display")
    {
        {
            auto target = makeTrackedContext(display1, pbuffer1, fbConfig1, gl1, "first");
            {
                auto source = makeTrackedContext(display2, pbuffer2, fbConfig2, gl2, "second");

                target = std::move(source);

                REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "pbuffer:first", "display:first"});
                REQUIRE(target.getDisplay() == display2);
                REQUIRE(target.getDrawable() == pbuffer2);
                REQUIRE(target.getPbuffer() == pbuffer2);
                REQUIRE(target.getFBConfig() == fbConfig2);
                REQUIRE(target.getGL() == gl2);

                REQUIRE(source.getDisplay() == nullptr);
                REQUIRE(source.getDrawable() == 0ul);
                REQUIRE(source.getPbuffer() == 0ul);
                REQUIRE(source.getFBConfig() == nullptr);
                REQUIRE(source.getGL() == nullptr);
            }

            // Destroying the moved-from source must not release the transferred handles.
            REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "pbuffer:first", "display:first"});
        }

        REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "pbuffer:first", "display:first", "gl:second", "pbuffer:second", "display:second"});
    }

    SECTION("Move assignment preserves an owned display when the incoming context borrows the same connection")
    {
        {
            auto target = makeTrackedContext(display1, pbuffer1, fbConfig1, gl1, "first");
            {
                // Source borrows display1 (non-owning DisplayResource) while owning its own pbuffer and GL context.
                detail::PbufferResource pbufferResource(pbuffer2,
                                                        [&releaseOrder](Context::PbufferHandle const released)
                                                        {
                                                            REQUIRE(released == pbuffer2);
                                                            releaseOrder.push_back("pbuffer:second");
                                                        });
                detail::GLContextResource glResource(gl2,
                                                     [&releaseOrder, gl2](Context::GLContextHandle const released)
                                                     {
                                                         REQUIRE(released == gl2);
                                                         releaseOrder.push_back("gl:second");
                                                     });
                auto source =
                    createContext(std::nullopt, display1, pbuffer2, fbConfig2, 0, detail::DisplayResource{}, std::move(pbufferResource), std::move(glResource));

                target = std::move(source);

                // First GL context and pbuffer must be destroyed, but display1 MUST remain open!
                REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "pbuffer:first"});
                REQUIRE(target.getDisplay() == display1);
                REQUIRE(target.getPbuffer() == pbuffer2);
                REQUIRE(target.getGL() == gl2);
                REQUIRE(source.getDisplay() == nullptr);
                REQUIRE(source.getGL() == nullptr);
            }

            REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "pbuffer:first"});
        }

        // Destroying target releases the incoming GL context and pbuffer first, then closes display1 last.
        REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "pbuffer:first", "gl:second", "pbuffer:second", "display:first"});
    }

    SECTION("Move assignment releases owned pbuffer when incoming context uses the same XID on a different display")
    {
        {
            auto target = makeTrackedContext(display1, pbuffer1, fbConfig1, gl1, "first");
            {
                // Source uses the same numeric drawable XID (pbuffer1) on display2 with a non-owning PbufferResource.
                // Because displays differ, target must release pbuffer1 before closing display1 instead of treating it as an alias.
                detail::DisplayResource displayResource(display2,
                                                        [&releaseOrder, display2](Context::DisplayHandle const released)
                                                        {
                                                            REQUIRE(released == display2);
                                                            releaseOrder.push_back("display:second");
                                                        });
                detail::GLContextResource glResource(gl2,
                                                     [&releaseOrder, gl2](Context::GLContextHandle const released)
                                                     {
                                                         REQUIRE(released == gl2);
                                                         releaseOrder.push_back("gl:second");
                                                     });
                auto source =
                    createContext(std::nullopt, display2, pbuffer1, fbConfig2, 0, std::move(displayResource), detail::PbufferResource{}, std::move(glResource));

                target = std::move(source);

                REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "pbuffer:first", "display:first"});
                REQUIRE(target.getDisplay() == display2);
                REQUIRE(target.getDrawable() == pbuffer1);
                REQUIRE(target.getPbuffer() == 0ul);
                REQUIRE(target.getFBConfig() == fbConfig2);
                REQUIRE(target.getGL() == gl2);
            }

            REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "pbuffer:first", "display:first"});
        }

        REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "pbuffer:first", "display:first", "gl:second", "display:second"});
    }

    SECTION("Self-move assignment is a safe no-op")
    {
        {
            auto context = makeTrackedContext(display1, pbuffer1, fbConfig1, gl1, "first");
            auto& selfRef = context;
            context = std::move(selfRef);

            REQUIRE(releaseOrder.empty());
            REQUIRE(context.getDisplay() == display1);
            REQUIRE(context.getDrawable() == pbuffer1);
            REQUIRE(context.getPbuffer() == pbuffer1);
            REQUIRE(context.getFBConfig() == fbConfig1);
            REQUIRE(context.getGL() == gl1);
        }

        REQUIRE(releaseOrder == std::vector<std::string>{"gl:first", "pbuffer:first", "display:first"});
    }

    SECTION("Default-constructed empty context handles operations safely")
    {
        clearCurrentGlxContext();
        Context empty{};

        REQUIRE(empty.getDisplay() == nullptr);
        REQUIRE(empty.getDrawable() == 0ul);
        REQUIRE(empty.getPbuffer() == 0ul);
        REQUIRE(empty.getFBConfig() == nullptr);
        REQUIRE(empty.getGL() == nullptr);
        REQUIRE_FALSE(empty.getWindow().has_value());

        auto enabled = empty.enable();
        REQUIRE(enabled);
        REQUIRE(enabled.value().getGL() == nullptr);

        empty.swapBuffers();
        empty.disable();

        REQUIRE_FALSE(empty.setSwapInterval(1));
        REQUIRE_FALSE(empty.swapInterval());
    }

    SECTION("Enabling a context with a null display handle fails cleanly")
    {
        auto context = createContext(std::nullopt,
                                     nullptr,
                                     pbuffer1,
                                     fbConfig1,
                                     0,
                                     detail::DisplayResource{},
                                     detail::PbufferResource{},
                                     detail::GLContextResource(gl1, [](Context::GLContextHandle) noexcept {}));
        auto result = context.enable();
        REQUIRE_FALSE(result);
        REQUIRE_FALSE(result.error().empty());
    }
}

TEST_CASE("XGL Context rejects null display handles", "[morpheus.gfx.gl4.xgl.context]")
{
    auto const windowAttribs = defaultWindowAttributes();
    auto const pbufferAttribs = defaultPbufferAttributes();

    auto const nullDisplayWindowDefault = Context::create(nullptr, Context::WindowHandle{1ul});
    REQUIRE_FALSE(nullDisplayWindowDefault);
    REQUIRE_FALSE(nullDisplayWindowDefault.error().empty());

    auto const nullDisplayWindowExplicit = Context::create(nullptr, Context::WindowHandle{1ul}, windowAttribs);
    REQUIRE_FALSE(nullDisplayWindowExplicit);
    REQUIRE_FALSE(nullDisplayWindowExplicit.error().empty());

    auto const nullDisplayHeadlessDefault = Context::create(static_cast<Context::DisplayHandle>(nullptr));
    REQUIRE_FALSE(nullDisplayHeadlessDefault);
    REQUIRE_FALSE(nullDisplayHeadlessDefault.error().empty());

    auto const nullDisplayHeadlessExplicit = Context::create(nullptr, pbufferAttribs);
    REQUIRE_FALSE(nullDisplayHeadlessExplicit);
    REQUIRE_FALSE(nullDisplayHeadlessExplicit.error().empty());
}

TEST_CASE("Create a windowed XGL Context", "[morpheus.gfx.gl4.xgl.context]")
{
    if (!hasDisplay())
    {
        // LCOV_EXCL_START
        WARN("Skipping live XGL windowed context tests because DISPLAY is not set.");
        return;
        // LCOV_EXCL_STOP
    }

    GIVEN("A newly constructed windowed XGL context")
    {
        auto window = gfx::x11::RenderWindow::create(hiddenWindowConfig("XGL Context Test Window"));
        INFO("RenderWindow::create error: " << (window.has_value() ? std::string_view{} : std::string_view{window.error()}));
        REQUIRE(window);

        auto const attributes = defaultWindowAttributes();
        auto context = Context::create(window.value().getDisplay(), window.value().getHandle(), attributes);
        INFO("Context::create error: " << (context.has_value() ? std::string_view{} : std::string_view{context.error()}));
        REQUIRE(context);
        REQUIRE(context.value().getDisplay() == window.value().getDisplay());
        REQUIRE(context.value().getDrawable() == window.value().getHandle());
        REQUIRE(context.value().getWindow() == window.value().getHandle());
        REQUIRE(context.value().getPbuffer() == 0ul);
        REQUIRE(context.value().getFBConfig() != nullptr);
        REQUIRE(context.value().getGL() != nullptr);

        clearCurrentGlxContext();
        auto const globalDisplay = glXGetCurrentDisplay();
        auto const globalDrawable = glXGetCurrentDrawable();
        auto const globalGL = glXGetCurrentContext();

        WHEN("enabling the context")
        {
            auto globalContext = context.value().enable();
            INFO("Context::enable error: " << (globalContext.has_value() ? std::string_view{} : std::string_view{globalContext.error()}));
            REQUIRE(globalContext);

            THEN("expect the context to be set as active and the global context for the thread to be returned")
            {
                REQUIRE(context.value().getDisplay() == glXGetCurrentDisplay());
                REQUIRE(context.value().getDrawable() == glXGetCurrentDrawable());
                REQUIRE(context.value().getGL() == glXGetCurrentContext());
                REQUIRE(globalContext.value().getDisplay() == globalDisplay);
                REQUIRE(globalContext.value().getDrawable() == globalDrawable);
                REQUIRE(globalContext.value().getGL() == globalGL);

                auto const* const version = gl::glGetString(static_cast<gl::GLenum>(GL_VERSION));
                REQUIRE(version != nullptr);

                context.value().swapBuffers();

                AND_WHEN("disabling the context")
                {
                    context.value().disable();

                    THEN("expect the global context to be restored")
                    {
                        REQUIRE(glXGetCurrentDisplay() == globalDisplay);
                        REQUIRE(glXGetCurrentDrawable() == globalDrawable);
                        REQUIRE(glXGetCurrentContext() == globalGL);
                    }
                }
            }
        }
    }

    SECTION("Default window attribute overload creates a valid OpenGL 4 context")
    {
        auto window = gfx::x11::RenderWindow::create(hiddenWindowConfig("XGL Default Window"));
        REQUIRE(window);

        auto context = Context::create(window.value().getDisplay(), window.value().getHandle());
        INFO("Context::create error: " << (context.has_value() ? std::string_view{} : std::string_view{context.error()}));
        REQUIRE(context);

        auto prev = context.value().enable();
        REQUIRE(prev);
        REQUIRE(glXGetCurrentContext() == context.value().getGL());

        gl::GLint majorVersion = 0;
        gl::GLint minorVersion = 0;
        gl::GLint profileMask = 0;
        gl::glGetIntegerv(static_cast<gl::GLenum>(GL_MAJOR_VERSION), &majorVersion);
        gl::glGetIntegerv(static_cast<gl::GLenum>(GL_MINOR_VERSION), &minorVersion);
        gl::glGetIntegerv(static_cast<gl::GLenum>(GL_CONTEXT_PROFILE_MASK), &profileMask);
        REQUIRE(majorVersion >= 4);
        REQUIRE(minorVersion >= 0);
        REQUIRE((static_cast<unsigned int>(profileMask) & static_cast<unsigned int>(GL_CONTEXT_CORE_PROFILE_BIT)) != 0u);

        context.value().disable();
    }
}

TEST_CASE("Create a headless XGL Context", "[morpheus.gfx.gl4.xgl.context]")
{
    if (!hasDisplay())
    {
        // LCOV_EXCL_START
        WARN("Skipping live XGL headless context tests because DISPLAY is not set.");
        return;
        // LCOV_EXCL_STOP
    }

    clearCurrentGlxContext();

    SECTION("Default headless context opens its own display and pbuffer")
    {
        auto context = Context::create();
        INFO("Context::create error: " << (context.has_value() ? std::string_view{} : std::string_view{context.error()}));
        REQUIRE(context);
        REQUIRE(context.value().getDisplay() != nullptr);
        REQUIRE(context.value().getPbuffer() != 0ul);
        REQUIRE(context.value().getDrawable() == context.value().getPbuffer());
        REQUIRE_FALSE(context.value().getWindow().has_value());
        REQUIRE(context.value().getFBConfig() != nullptr);
        REQUIRE(context.value().getGL() != nullptr);

        auto prev = context.value().enable();
        REQUIRE(prev);
        REQUIRE(glXGetCurrentContext() == context.value().getGL());
        REQUIRE(glXGetCurrentDrawable() == context.value().getPbuffer());
        REQUIRE(gl::glGetString(static_cast<gl::GLenum>(GL_VERSION)) != nullptr);

        context.value().swapBuffers();
        clearCurrentGlxContext();
        REQUIRE(glXGetCurrentContext() == nullptr);
    }

    SECTION("Default headless context on an existing display borrows that display")
    {
        auto owner = Context::create();
        REQUIRE(owner);

        auto borrowed = Context::create(owner.value().getDisplay());
        INFO("Borrowed Context::create error: " << (borrowed.has_value() ? std::string_view{} : std::string_view{borrowed.error()}));
        REQUIRE(borrowed);
        REQUIRE(borrowed.value().getDisplay() == owner.value().getDisplay());
        REQUIRE(borrowed.value().getPbuffer() != 0ul);
        REQUIRE(borrowed.value().getGL() != nullptr);
    }

    SECTION("Unterminated attribute list including trailing zero value is handled safely")
    {
        std::array<Context::PixelFormatAttribute, 10> const unterminated{
            GLX_DRAWABLE_TYPE,
            GLX_PBUFFER_BIT,
            GLX_RENDER_TYPE,
            GLX_RGBA_BIT,
            GLX_RED_SIZE,
            8,
            GLX_GREEN_SIZE,
            8,
            GLX_ALPHA_SIZE,
            0,
        };
        auto context = Context::create(unterminated);
        INFO("Context::create error: " << (context.has_value() ? std::string_view{} : std::string_view{context.error()}));
        REQUIRE(context);
        REQUIRE(context.value().getGL() != nullptr);
        REQUIRE(context.value().getPbuffer() != 0ul);
    }
}

TEST_CASE("XGL Context switching, sharing, lifecycle, and error handling", "[morpheus.gfx.gl4.xgl.context]")
{
    if (!hasDisplay())
    {
        // LCOV_EXCL_START
        WARN("Skipping live XGL lifecycle tests because DISPLAY is not set.");
        return;
        // LCOV_EXCL_STOP
    }

    auto const pbufferAttribs = defaultPbufferAttributes();
    auto const windowAttribs = defaultWindowAttributes();
    clearCurrentGlxContext();

    SECTION("Enabling a second shared context returns the first and allows restoring it")
    {
        auto first = Context::create(pbufferAttribs);
        INFO("First Context::create error: " << (first.has_value() ? std::string_view{} : std::string_view{first.error()}));
        REQUIRE(first);

        auto second = Context::create(first.value().getDisplay(), pbufferAttribs, {}, first.value().getGL());
        INFO("Second Context::create error: " << (second.has_value() ? std::string_view{} : std::string_view{second.error()}));
        REQUIRE(second);
        REQUIRE(second.value().getDisplay() == first.value().getDisplay());
        REQUIRE(second.value().getGL() != first.value().getGL());

        auto prevFromFirst = first.value().enable();
        REQUIRE(prevFromFirst);
        REQUIRE(glXGetCurrentContext() == first.value().getGL());
        REQUIRE(prevFromFirst.value().getGL() == nullptr);

        auto prevFromSecond = second.value().enable();
        REQUIRE(prevFromSecond);
        REQUIRE(glXGetCurrentContext() == second.value().getGL());
        REQUIRE(prevFromSecond.value().getGL() == first.value().getGL());
        REQUIRE(prevFromSecond.value().getDrawable() == first.value().getDrawable());

        auto restored = prevFromSecond.value().enable();
        REQUIRE(restored);
        REQUIRE(glXGetCurrentContext() == first.value().getGL());

        auto cleared = prevFromFirst.value().enable();
        REQUIRE(cleared);
        REQUIRE(glXGetCurrentContext() == nullptr);
    }

    SECTION("Move construction transfers live GLX ownership")
    {
        auto original = Context::create(pbufferAttribs);
        REQUIRE(original);
        auto const displayHandle = original.value().getDisplay();
        auto const pbufferHandle = original.value().getPbuffer();
        auto const glHandle = original.value().getGL();

        Context moved{std::move(original.value())};
        REQUIRE(moved.getDisplay() == displayHandle);
        REQUIRE(moved.getPbuffer() == pbufferHandle);
        REQUIRE(moved.getGL() == glHandle);
        REQUIRE(original.value().getDisplay() == nullptr);
        REQUIRE(original.value().getPbuffer() == 0ul);
        REQUIRE(original.value().getGL() == nullptr);

        auto prev = moved.enable();
        REQUIRE(prev);
        REQUIRE(glXGetCurrentContext() == glHandle);
        moved.disable();
        REQUIRE(glXGetCurrentContext() == nullptr);
    }

    SECTION("Move assignment replaces an active context and transfers ownership from another window")
    {
        auto firstWindow = gfx::x11::RenderWindow::create(hiddenWindowConfig("XGL Move Assign First Window"));
        auto secondWindow = gfx::x11::RenderWindow::create(hiddenWindowConfig("XGL Move Assign Second Window"));
        REQUIRE(firstWindow);
        REQUIRE(secondWindow);

        auto first = Context::create(firstWindow.value().getDisplay(), firstWindow.value().getHandle(), windowAttribs);
        REQUIRE(first);
        auto const firstGL = first.value().getGL();

        auto prev = first.value().enable();
        REQUIRE(prev);
        REQUIRE(glXGetCurrentContext() == firstGL);

        Context::DisplayHandle secondDisplay = nullptr;
        Context::DrawableHandle secondDrawable = 0ul;
        Context::GLContextHandle secondGL = nullptr;
        {
            auto second = Context::create(secondWindow.value().getDisplay(), secondWindow.value().getHandle(), windowAttribs);
            REQUIRE(second);
            secondDisplay = second.value().getDisplay();
            secondDrawable = second.value().getDrawable();
            secondGL = second.value().getGL();
            REQUIRE(secondGL != firstGL);

            first.value() = std::move(second.value());

            REQUIRE(first.value().getDisplay() == secondDisplay);
            REQUIRE(first.value().getDrawable() == secondDrawable);
            REQUIRE(first.value().getGL() == secondGL);
            REQUIRE(second.value().getDisplay() == nullptr);
            REQUIRE(second.value().getGL() == nullptr);
            REQUIRE(glXGetCurrentContext() == nullptr);
        }

        auto activated = first.value().enable();
        REQUIRE(activated);
        REQUIRE(glXGetCurrentDisplay() == secondDisplay);
        REQUIRE(glXGetCurrentDrawable() == secondDrawable);
        REQUIRE(glXGetCurrentContext() == secondGL);

        first.value().disable();
        REQUIRE(glXGetCurrentContext() == nullptr);
    }

    SECTION("Move assignment replaces a context created for the same window")
    {
        auto window = gfx::x11::RenderWindow::create(hiddenWindowConfig("XGL Move Assign Same Window"));
        REQUIRE(window);

        auto first = Context::create(window.value().getDisplay(), window.value().getHandle(), windowAttribs);
        auto second = Context::create(window.value().getDisplay(), window.value().getHandle(), windowAttribs);
        REQUIRE(first);
        REQUIRE(second);
        REQUIRE(first.value().getGL() != second.value().getGL());

        auto const secondGL = second.value().getGL();
        first.value() = std::move(second.value());
        REQUIRE(first.value().getGL() == secondGL);
        REQUIRE(second.value().getGL() == nullptr);

        auto prev = first.value().enable();
        REQUIRE(prev);
        REQUIRE(glXGetCurrentContext() == secondGL);
        first.value().disable();
    }

    SECTION("Self-move assignment preserves a live context")
    {
        auto context = Context::create(pbufferAttribs);
        REQUIRE(context);
        auto const glHandle = context.value().getGL();

        auto& selfRef = context.value();
        context.value() = std::move(selfRef);

        REQUIRE(context.value().getGL() == glHandle);
        auto prev = context.value().enable();
        REQUIRE(prev);
        REQUIRE(glXGetCurrentContext() == glHandle);
        context.value().disable();
    }

    SECTION("Destroying an active context clears the current thread context")
    {
        {
            auto scoped = Context::create(pbufferAttribs);
            REQUIRE(scoped);
            auto prev = scoped.value().enable();
            REQUIRE(prev);
            REQUIRE(glXGetCurrentContext() == scoped.value().getGL());
        }
        REQUIRE(glXGetCurrentContext() == nullptr);
    }

    SECTION("Move assignment from an empty context clears an active owning context")
    {
        Context target{};
        Context empty{};
        auto created = Context::create(pbufferAttribs);
        REQUIRE(created);

        target = std::move(created.value());
        auto prev = target.enable();
        REQUIRE(prev);
        REQUIRE(glXGetCurrentContext() == target.getGL());

        target = std::move(empty);
        REQUIRE(target.getGL() == nullptr);
        REQUIRE(glXGetCurrentContext() == nullptr);
    }

    SECTION("Move assignment from a borrowed-display shared context preserves the live display connection")
    {
        auto owner = Context::create(pbufferAttribs);
        REQUIRE(owner);
        auto* const sharedDisplay = owner.value().getDisplay();

        auto borrower = Context::create(sharedDisplay, pbufferAttribs, {}, owner.value().getGL());
        REQUIRE(borrower);
        auto const borrowerGL = borrower.value().getGL();

        owner.value() = std::move(borrower.value());
        REQUIRE(owner.value().getDisplay() == sharedDisplay);
        REQUIRE(owner.value().getGL() == borrowerGL);

        auto prev = owner.value().enable();
        REQUIRE(prev);
        REQUIRE(glXGetCurrentDisplay() == sharedDisplay);
        REQUIRE(glXGetCurrentContext() == borrowerGL);
        owner.value().disable();
    }

    SECTION("Move assignment between an owning headless context and its own current snapshot keeps resources alive")
    {
        auto owner = Context::create(pbufferAttribs);
        REQUIRE(owner);
        auto* const originalDisplay = owner.value().getDisplay();
        auto const originalPbuffer = owner.value().getPbuffer();
        auto const originalFBConfig = owner.value().getFBConfig();
        auto const originalGL = owner.value().getGL();
        REQUIRE(originalFBConfig != nullptr);

        auto prev = owner.value().enable();
        REQUIRE(prev);
        REQUIRE(glXGetCurrentContext() == originalGL);

        // Capture a non-owning snapshot of owner and move-assign it back into owner.
        Context snapshot{};
        REQUIRE(snapshot.getDisplay() == originalDisplay);
        REQUIRE(snapshot.getDrawable() == originalPbuffer);
        REQUIRE(snapshot.getFBConfig() == nullptr);
        REQUIRE(snapshot.getGL() == originalGL);

        owner.value() = std::move(snapshot);
        REQUIRE(owner.value().getDisplay() == originalDisplay);
        REQUIRE(owner.value().getDrawable() == originalPbuffer);
        REQUIRE(owner.value().getPbuffer() == originalPbuffer);
        REQUIRE(owner.value().getFBConfig() == originalFBConfig);
        REQUIRE(owner.value().getGL() == originalGL);
        REQUIRE(snapshot.getGL() == nullptr);
        REQUIRE(glXGetCurrentContext() == originalGL);

        owner.value().disable();
        REQUIRE(glXGetCurrentContext() == nullptr);

        // Verify the context is still live and activatable after snapshot self-alias move.
        auto reactivated = owner.value().enable();
        REQUIRE(reactivated);
        REQUIRE(glXGetCurrentContext() == originalGL);

        // Also verify moving the owner into a non-owning snapshot transfers ownership cleanly without destroying the handle.
        Context receiver{};
        REQUIRE(receiver.getGL() == originalGL);
        receiver = std::move(owner.value());
        REQUIRE(receiver.getGL() == originalGL);
        REQUIRE(receiver.getPbuffer() == originalPbuffer);
        REQUIRE(receiver.getFBConfig() == originalFBConfig);
        REQUIRE(owner.value().getGL() == nullptr);
        REQUIRE(owner.value().getFBConfig() == nullptr);
        REQUIRE(glXGetCurrentContext() == originalGL);
        receiver.disable();

        // Also verify assigning a non-owning snapshot of a windowed context back into its owner preserves mOwningWindow and mFBConfig.
        auto window = gfx::x11::RenderWindow::create(hiddenWindowConfig("XGL Snapshot Alias Window"));
        REQUIRE(window);
        auto windowOwner = Context::create(window.value().getDisplay(), window.value().getHandle(), windowAttribs);
        REQUIRE(windowOwner);
        auto const windowFBConfig = windowOwner.value().getFBConfig();
        REQUIRE(windowFBConfig != nullptr);
        auto winPrev = windowOwner.value().enable();
        REQUIRE(winPrev);

        Context winSnapshot{};
        windowOwner.value() = std::move(winSnapshot);
        REQUIRE(windowOwner.value().getWindow() == window.value().getHandle());
        REQUIRE(windowOwner.value().getFBConfig() == windowFBConfig);
        REQUIRE(windowOwner.value().getGL() == glXGetCurrentContext());
        windowOwner.value().disable();
    }

    SECTION("glbinding context-switch callback can destroy another XGL context without deadlocking")
    {
        auto target = Context::create(pbufferAttribs);
        auto victim = Context::create(pbufferAttribs);
        REQUIRE(target);
        REQUIRE(victim);

        fn::optional<Context> toDestroy(std::move(victim).value());
        bool callbackInvoked = false;
        static fn::optional<Context>* activeVictim = nullptr;
        static bool* activeFlag = nullptr;
        static bool callbackRegistered = false;

        if (!callbackRegistered)
        {
            glbinding::addContextSwitchCallback(
                [](glbinding::ContextHandle)
                {
                    if (activeVictim != nullptr && activeVictim->has_value())
                    {
                        activeVictim->reset();
                        if (activeFlag != nullptr)
                        {
                            *activeFlag = true;
                        }
                    }
                });
            callbackRegistered = true;
        }

        activeVictim = &toDestroy;
        activeFlag = &callbackInvoked;
        auto prev = target.value().enable();
        activeVictim = nullptr;
        activeFlag = nullptr;

        REQUIRE(prev);
        REQUIRE(callbackInvoked);
        REQUIRE_FALSE(toDestroy.has_value());
        REQUIRE(glXGetCurrentContext() == target.value().getGL());
        target.value().disable();
    }

    SECTION("Swap interval queries and updates behave cleanly")
    {
        auto window = gfx::x11::RenderWindow::create(hiddenWindowConfig("XGL Swap Interval Window"));
        REQUIRE(window);
        auto* const display = window.value().getDisplay();
        auto context = Context::create(display, window.value().getHandle(), windowAttribs);
        REQUIRE(context);

        auto prev = context.value().enable();
        REQUIRE(prev);

        char const* const extensionsStr = glXQueryExtensionsString(display, DefaultScreen(display));
        std::string_view const extensions = extensionsStr != nullptr ? std::string_view{extensionsStr} : std::string_view{};
        bool const hasExt = detail::hasExtension(extensions, "GLX_EXT_swap_control");
        bool const hasMesa = detail::hasExtension(extensions, "GLX_MESA_swap_control");
        bool const hasSgi = detail::hasExtension(extensions, "GLX_SGI_swap_control");
        bool const isDirect = glXIsDirect(display, context.value().getGL()) == True;

        if (hasExt || (isDirect && hasMesa))
        {
            // LCOV_EXCL_START
            // Requires a GLX driver advertising GLX_EXT_swap_control or GLX_MESA_swap_control (not available under Xvfb).
            auto const setResult = context.value().setSwapInterval(0);
            INFO("setSwapInterval(0) error: " << (setResult.has_value() ? std::string_view{} : std::string_view{setResult.error()}));
            REQUIRE(setResult);

            auto const queryResult = context.value().swapInterval();
            INFO("swapInterval() error: " << (queryResult.has_value() ? std::string_view{} : std::string_view{queryResult.error()}));
            REQUIRE(queryResult);
            REQUIRE(queryResult.value() == 0);
            // LCOV_EXCL_STOP
        }
        else if (hasSgi)
        {
            // LCOV_EXCL_START
            // Requires a GLX driver advertising GLX_SGI_swap_control (not available under Xvfb).
            auto const setResult = context.value().setSwapInterval(1);
            INFO("setSwapInterval(1) error: " << (setResult.has_value() ? std::string_view{} : std::string_view{setResult.error()}));
            REQUIRE(setResult);

            REQUIRE_FALSE(context.value().setSwapInterval(0));
            REQUIRE_FALSE(context.value().swapInterval());
            // LCOV_EXCL_STOP
        }
        else
        {
            auto const setResult = context.value().setSwapInterval(0);
            REQUIRE_FALSE(setResult);
            REQUIRE_FALSE(setResult.error().empty());

            auto const queryResult = context.value().swapInterval();
            REQUIRE_FALSE(queryResult);
            REQUIRE_FALSE(queryResult.error().empty());
        }

        context.value().disable();
    }

    SECTION("Invalid windows, attributes, and versions return unexpected errors without terminating")
    {
        auto window = gfx::x11::RenderWindow::create(hiddenWindowConfig("XGL Error Handling Window"));
        REQUIRE(window);
        auto* const display = window.value().getDisplay();
        auto const handle = window.value().getHandle();

        auto const zeroWindow = Context::create(display, Context::WindowHandle{0ul}, windowAttribs);
        REQUIRE_FALSE(zeroWindow);
        REQUIRE_FALSE(zeroWindow.error().empty());

        auto const bogusWindow = Context::create(display, Context::WindowHandle{0x7FFFFFFFul}, windowAttribs);
        REQUIRE_FALSE(bogusWindow);
        REQUIRE_FALSE(bogusWindow.error().empty());

        auto const emptyAttribs = Context::create(display, handle, std::span<Context::PixelFormatAttribute const>{});
        REQUIRE_FALSE(emptyAttribs);
        REQUIRE_FALSE(emptyAttribs.error().empty());

        auto const emptyHeadless = Context::create(std::span<Context::PixelFormatAttribute const>{});
        REQUIRE_FALSE(emptyHeadless);
        REQUIRE_FALSE(emptyHeadless.error().empty());

        std::array<Context::PixelFormatAttribute, 3> const malformedAttribs{GLX_RED_SIZE, 8, GLX_GREEN_SIZE};
        auto const malformedResult = Context::create(malformedAttribs);
        REQUIRE_FALSE(malformedResult);
        REQUIRE_FALSE(malformedResult.error().empty());

        std::array<Context::PixelFormatAttribute, 5> const impossibleAttribs{
            GLX_DRAWABLE_TYPE,
            GLX_PBUFFER_BIT,
            GLX_RED_SIZE,
            1024,
            None,
        };
        auto const impossibleResult = Context::create(impossibleAttribs);
        REQUIRE_FALSE(impossibleResult);
        REQUIRE_FALSE(impossibleResult.error().empty());

        auto const impossibleWindowResult = Context::create(display, handle, impossibleAttribs);
        REQUIRE_FALSE(impossibleWindowResult);
        REQUIRE_FALSE(impossibleWindowResult.error().empty());

        std::array<Context::PixelFormatAttribute, 3> const nonRenderableAttribs{
            GLX_X_RENDERABLE,
            False,
            None,
        };
        auto const nonMatchingVisualResult = Context::create(display, handle, nonRenderableAttribs);
        REQUIRE_FALSE(nonMatchingVisualResult);
        REQUIRE_FALSE(nonMatchingVisualResult.error().empty());

        auto const invalidVersion = Context::create(Context::Attributes{.majorVersion = 0, .minorVersion = 0});
        REQUIRE_FALSE(invalidVersion);
        REQUIRE_FALSE(invalidVersion.error().empty());

        auto const unsupportedVersion = Context::create(Context::Attributes{.majorVersion = 99, .minorVersion = 0});
        REQUIRE_FALSE(unsupportedVersion);
        REQUIRE_FALSE(unsupportedVersion.error().empty());

        auto const unsupportedWindowVersion = Context::create(display, handle, windowAttribs, Context::Attributes{.majorVersion = 99, .minorVersion = 0});
        REQUIRE_FALSE(unsupportedWindowVersion);
        REQUIRE_FALSE(unsupportedWindowVersion.error().empty());
    }
}

} // namespace morpheus::gfx::gl4::xgl
