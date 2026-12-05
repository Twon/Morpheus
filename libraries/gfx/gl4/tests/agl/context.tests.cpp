#include <morpheus/gfx/gl4/agl/context.hpp>
#include <morpheus/gfx/gl4/agl/verify.hpp>

#include <catch2/catch_all.hpp>

#include <array>
#include <span>
#include <utility>

namespace morpheus::gfx::gl4::agl
{

namespace
{

constexpr auto defaultCoreAttributes() -> std::array<CGLPixelFormatAttribute, 12>
{
    return {
        kCGLPFAOpenGLProfile,
        static_cast<CGLPixelFormatAttribute>(kCGLOGLPVersion_GL4_Core),
        kCGLPFAColorSize,
        static_cast<CGLPixelFormatAttribute>(24),
        kCGLPFAAlphaSize,
        static_cast<CGLPixelFormatAttribute>(8),
        kCGLPFADepthSize,
        static_cast<CGLPixelFormatAttribute>(24),
        kCGLPFAStencilSize,
        static_cast<CGLPixelFormatAttribute>(8),
        kCGLPFADoubleBuffer,
        static_cast<CGLPixelFormatAttribute>(0),
    };
}

} // namespace

TEST_CASE("Create an AGL Context", "[morpheus.gfx.gl4.agl.context]")
{
    GIVEN("A newly constructed AGL context")
    {
        auto const attributes = defaultCoreAttributes();
        auto context = Context::create(attributes);
        REQUIRE(context);
        REQUIRE(context.value().getPixelFormat() != nullptr);
        REQUIRE(context.value().getGL() != nullptr);
        REQUIRE(context.value().getNativeContext() == nullptr);

        CGLSetCurrentContext(nullptr);
        auto const globalGL = CGLGetCurrentContext();

        WHEN("enabling the context")
        {
            auto globalContext = context.value().enable();
            REQUIRE(globalContext);

            THEN("expect the context to be set as active and the global context for the thread to be returned")
            {
                REQUIRE(context.value().getGL() == CGLGetCurrentContext());
                REQUIRE(globalContext.value().getGL() == globalGL);
                REQUIRE(globalContext.value().getPixelFormat() == nullptr);

                auto const* const version = gl::glGetString(static_cast<gl::GLenum>(GL_VERSION));
                REQUIRE(version != nullptr);

                AND_WHEN("disabling the context")
                {
                    context.value().disable();

                    THEN("expect the global context to be restored")
                    {
                        REQUIRE(CGLGetCurrentContext() == globalGL);
                    }
                }
            }
        }
    }
}

TEST_CASE("AGL Context switching, sharing, and lifecycle", "[morpheus.gfx.gl4.agl.context]")
{
    auto const attributes = defaultCoreAttributes();
    CGLSetCurrentContext(nullptr);

    SECTION("Enabling a second context returns the first and allows restoring it")
    {
        auto first = Context::create(attributes);
        REQUIRE(first);
        auto second = Context::create(attributes, first.value().getGL());
        REQUIRE(second);

        auto prevFromFirst = first.value().enable();
        REQUIRE(prevFromFirst);
        REQUIRE(CGLGetCurrentContext() == first.value().getGL());

        auto prevFromSecond = second.value().enable();
        REQUIRE(prevFromSecond);
        REQUIRE(CGLGetCurrentContext() == second.value().getGL());
        REQUIRE(prevFromSecond.value().getGL() == first.value().getGL());
        REQUIRE(prevFromSecond.value().getPixelFormat() == first.value().getPixelFormat());

        auto restored = prevFromSecond.value().enable();
        REQUIRE(restored);
        REQUIRE(CGLGetCurrentContext() == first.value().getGL());

        auto cleared = prevFromFirst.value().enable();
        REQUIRE(cleared);
        REQUIRE(CGLGetCurrentContext() == nullptr);
    }

    SECTION("Move construction transfers ownership")
    {
        auto original = Context::create(attributes);
        REQUIRE(original);
        auto const glHandle = original.value().getGL();
        auto const pfHandle = original.value().getPixelFormat();

        Context moved{std::move(original.value())};
        REQUIRE(moved.getGL() == glHandle);
        REQUIRE(moved.getPixelFormat() == pfHandle);
        REQUIRE(original.value().getGL() == nullptr);
        REQUIRE(original.value().getPixelFormat() == nullptr);

        auto prev = moved.enable();
        REQUIRE(prev);
        REQUIRE(CGLGetCurrentContext() == glHandle);
        moved.disable();
    }

    SECTION("Destroying an active context clears the current thread context")
    {
        {
            auto scoped = Context::create(attributes);
            REQUIRE(scoped);
            auto prev = scoped.value().enable();
            REQUIRE(prev);
            REQUIRE(CGLGetCurrentContext() == scoped.value().getGL());
        }
        REQUIRE(CGLGetCurrentContext() == nullptr);
    }

    SECTION("Attribute list without trailing zero terminator is handled safely")
    {
        std::array<CGLPixelFormatAttribute, 4> const unterminated{
            kCGLPFAOpenGLProfile,
            static_cast<CGLPixelFormatAttribute>(kCGLOGLPVersion_GL4_Core),
            kCGLPFAColorSize,
            static_cast<CGLPixelFormatAttribute>(24),
        };
        auto context = Context::create(unterminated);
        REQUIRE(context);
        REQUIRE(context.value().getGL() != nullptr);
    }

    SECTION("Invalid or empty attributes return an unexpected error")
    {
        auto emptyResult = Context::create(std::span<CGLPixelFormatAttribute const>{});
        REQUIRE_FALSE(emptyResult);
        REQUIRE_FALSE(emptyResult.error().empty());

        std::array<CGLPixelFormatAttribute, 2> const invalidAttributes{
            static_cast<CGLPixelFormatAttribute>(999999),
            static_cast<CGLPixelFormatAttribute>(0),
        };
        auto invalidResult = Context::create(invalidAttributes);
        REQUIRE_FALSE(invalidResult);
        REQUIRE_FALSE(invalidResult.error().empty());
    }
}

} // namespace morpheus::gfx::gl4::agl
