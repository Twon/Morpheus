#include "morpheus/core/conformance/mdspan.hpp"
#include "morpheus/core/serialisation/adapters/std/mdspan.hpp"
#include "morpheus/core/serialisation/mock/reader.hpp"
#include "morpheus/core/serialisation/mock/serialisers.hpp"
#include "morpheus/core/serialisation/mock/writer.hpp"
#include "morpheus/core/serialisation/read_serialiser.hpp"
#include "morpheus/core/serialisation/serialisers.hpp"
#include "morpheus/core/serialisation/write_serialiser.hpp"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace morpheus::serialisation
{

using namespace ::testing;

namespace
{

template <typename Serialiser, typename T>
concept CanDeserialiseInto = requires(Serialiser& s, T& value) { serialisation::deserialise(s, value); };

struct ProxyRef
{
    int* ptr;

    ProxyRef const& operator=(int const v) const
    {
        *ptr = v;
        return *this;
    }

    operator int() const { return *ptr; }
};

struct ProxyAccessor
{
    using offset_policy = ProxyAccessor;
    using element_type = int;
    using reference = ProxyRef;
    using data_handle_type = int*;

    constexpr reference access(data_handle_type const p, std::size_t const i) const noexcept { return ProxyRef{p + i}; }
    constexpr data_handle_type offset(data_handle_type const p, std::size_t const i) const noexcept { return p + i; }
};

struct ReadOnlyProxyRef
{
    int const* ptr;

    operator int() const { return *ptr; }
};

struct ReadOnlyProxyAccessor
{
    using offset_policy = ReadOnlyProxyAccessor;
    using element_type = int;
    using reference = ReadOnlyProxyRef;
    using data_handle_type = int const*;

    constexpr reference access(data_handle_type const p, std::size_t const i) const noexcept { return ReadOnlyProxyRef{p + i}; }
    constexpr data_handle_type offset(data_handle_type const p, std::size_t const i) const noexcept { return p + i; }
};

static_assert(CanDeserialiseInto<MockedReadSerialiser<>, conf::md::mdspan<int, conf::md::dextents<std::size_t, 2>>>);
static_assert(!CanDeserialiseInto<MockedReadSerialiser<>, conf::md::mdspan<int const, conf::md::dextents<std::size_t, 2>>>);
static_assert(CanDeserialiseInto<MockedReadSerialiser<>, conf::md::mdspan<int, conf::md::dextents<std::size_t, 2>, conf::md::layout_right, ProxyAccessor>>);
static_assert(
    !CanDeserialiseInto<MockedReadSerialiser<>, conf::md::mdspan<int, conf::md::dextents<std::size_t, 2>, conf::md::layout_right, ReadOnlyProxyAccessor>>);

} // namespace

TEST_CASE("Verify serialisation of rank-0 mdspan", "[morpheus.serialisation.mdspan.serialise.rank0]")
{
    GIVEN("A rank-0 mdspan holding a single value")
    {
        int scalar = 42;
        conf::md::mdspan<int, conf::md::extents<std::size_t>> const view(&scalar);

        THEN("Expect the single scalar element to be written directly")
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(42)))).Times(1);

            WHEN("Serialising the mdspan")
            {
                serialiser.serialise(view);
            }
        }
    }
}

TEST_CASE("Verify serialisation of rank-1 mdspan", "[morpheus.serialisation.mdspan.serialise.rank1]")
{
    GIVEN("A 1D mdspan with dynamic extent")
    {
        std::array<int, 4> data{10, 20, 30, 40};
        conf::md::mdspan const view(data.data(), data.size());

        THEN("Expect a single sequence of elements on the underlying writer")
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(4))).Times(1);
            for (int const elem : data)
            {
                EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(elem)))).Times(1);
            }
            EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);

            WHEN("Serialising the mdspan")
            {
                serialiser.serialise(view);
            }
        }
    }
}

TEST_CASE("Verify serialisation of rank-2 mdspan", "[morpheus.serialisation.mdspan.serialise.rank2]")
{
    GIVEN("A 2x3 mdspan over const elements with static and dynamic extents")
    {
        std::array<int, 6> const data{1, 2, 3, 4, 5, 6};
        conf::md::mdspan<int const, conf::md::extents<std::size_t, 2, conf::md::dynamic_extent>> const view(data.data(), 3);

        THEN("Expect nested sequences matching the 2x3 shape")
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(2))).Times(1);
            EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(3))).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(1)))).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(2)))).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(3)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(3))).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(4)))).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(5)))).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(6)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);
            EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);

            WHEN("Serialising the mdspan")
            {
                serialiser.serialise(view);
            }
        }
    }
}

TEST_CASE("Verify serialisation of rank-3 mdspan", "[morpheus.serialisation.mdspan.serialise.rank3]")
{
    GIVEN("A 2x2x2 mdspan")
    {
        std::array<int, 8> data{1, 2, 3, 4, 5, 6, 7, 8};
        conf::md::mdspan const view(data.data(), 2, 2, 2);

        THEN("Expect 3-level nested sequences")
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(2))).Times(1);
            for (int outer = 0; outer < 2; ++outer)
            {
                EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(2))).Times(1);
                for (int mid = 0; mid < 2; ++mid)
                {
                    EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(2))).Times(1);
                    for (int inner = 0; inner < 2; ++inner)
                    {
                        EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(view[outer, mid, inner])))).Times(1);
                    }
                    EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);
                }
                EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);
            }
            EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);

            WHEN("Serialising the mdspan")
            {
                serialiser.serialise(view);
            }
        }
    }
}

TEST_CASE("Verify serialisation of layout_left mdspan preserves logical index order", "[morpheus.serialisation.mdspan.serialise.layout_left]")
{
    GIVEN("A 2x3 column-major (layout_left) mdspan")
    {
        // Column-major storage for logical matrix:
        // [ 1, 2, 3 ]
        // [ 4, 5, 6 ]
        std::array<int, 6> const colMajorData{1, 4, 2, 5, 3, 6};
        conf::md::mdspan<int const, conf::md::extents<std::size_t, 2, 3>, conf::md::layout_left> const view(colMajorData.data());

        THEN("Expect elements written in logical row-major index order")
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(2))).Times(1);
            EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(3))).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(1)))).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(2)))).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(3)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(3))).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(4)))).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(5)))).Times(1);
            EXPECT_CALL(serialiser.writer(), write(Matcher<int>(Eq(6)))).Times(1);
            EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);
            EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);

            WHEN("Serialising the layout_left mdspan")
            {
                serialiser.serialise(view);
            }
        }
    }
}

TEST_CASE("Verify serialisation of empty mdspan", "[morpheus.serialisation.mdspan.serialise.empty]")
{
    GIVEN("A 0x3 mdspan")
    {
        conf::md::mdspan<int, conf::md::dextents<std::size_t, 2>> const view(nullptr, 0, 3);

        THEN("Expect a single empty sequence")
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(0))).Times(1);
            EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);

            WHEN("Serialising the empty mdspan")
            {
                serialiser.serialise(view);
            }
        }
    }

    GIVEN("A 2x0 mdspan")
    {
        conf::md::mdspan<int, conf::md::dextents<std::size_t, 2>> const view(nullptr, 2, 0);

        THEN("Expect two empty nested sequences")
        {
            InSequence const seq;
            MockedWriteSerialiser serialiser;
            EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(2))).Times(1);
            EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(0))).Times(1);
            EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);
            EXPECT_CALL(serialiser.writer(), beginSequence(std::optional<std::size_t>(0))).Times(1);
            EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);
            EXPECT_CALL(serialiser.writer(), endSequence()).Times(1);

            WHEN("Serialising the 2x0 mdspan")
            {
                serialiser.serialise(view);
            }
        }
    }
}

TEST_CASE("Verify deserialisation of rank-0 mdspan", "[morpheus.serialisation.mdspan.deserialise.rank0]")
{
    GIVEN("A rank-0 mdspan target")
    {
        int scalar = 0;
        conf::md::mdspan<int, conf::md::extents<std::size_t>> view(&scalar);

        THEN("Expect a single scalar read into the target")
        {
            InSequence const seq;
            MockedReadSerialiser<> serialiser;
            EXPECT_CALL(serialiser.reader(), read(Matcher<int>(_))).WillOnce(Return(99));

            WHEN("Deserialising into the mdspan")
            {
                serialiser.deserialise(view);
                REQUIRE(scalar == 99);
            }
        }
    }
}

TEST_CASE("Verify deserialisation of rank-2 mdspan", "[morpheus.serialisation.mdspan.deserialise.rank2]")
{
    GIVEN("A 2x3 mdspan target")
    {
        std::array<int, 6> buffer{};
        conf::md::mdspan view(buffer.data(), 2, 3);

        THEN("Expect nested sequence reads populating the buffer")
        {
            InSequence const seq;
            MockedReadSerialiser<> serialiser;
            EXPECT_CALL(serialiser.reader(), beginSequence()).WillOnce(Return(std::optional<std::size_t>(2)));
            EXPECT_CALL(serialiser.reader(), beginSequence()).WillOnce(Return(std::optional<std::size_t>(3)));
            EXPECT_CALL(serialiser.reader(), read(Matcher<int>(_))).WillOnce(Return(1));
            EXPECT_CALL(serialiser.reader(), read(Matcher<int>(_))).WillOnce(Return(2));
            EXPECT_CALL(serialiser.reader(), read(Matcher<int>(_))).WillOnce(Return(3));
            EXPECT_CALL(serialiser.reader(), endSequence()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginSequence()).WillOnce(Return(std::optional<std::size_t>(3)));
            EXPECT_CALL(serialiser.reader(), read(Matcher<int>(_))).WillOnce(Return(4));
            EXPECT_CALL(serialiser.reader(), read(Matcher<int>(_))).WillOnce(Return(5));
            EXPECT_CALL(serialiser.reader(), read(Matcher<int>(_))).WillOnce(Return(6));
            EXPECT_CALL(serialiser.reader(), endSequence()).Times(1);
            EXPECT_CALL(serialiser.reader(), endSequence()).Times(1);

            WHEN("Deserialising into the mdspan")
            {
                serialiser.deserialise(view);
                REQUIRE(buffer == std::array<int, 6>{1, 2, 3, 4, 5, 6});
            }
        }
    }
}

TEST_CASE("Verify deserialisation throws on extent mismatch", "[morpheus.serialisation.mdspan.deserialise.mismatch]")
{
    GIVEN("A 2x3 mdspan target and a reader reporting a mismatched sequence length")
    {
        std::array<int, 6> buffer{};
        conf::md::mdspan view(buffer.data(), 2, 3);

        MockedReadSerialiser<> serialiser;
        EXPECT_CALL(serialiser.reader(), beginSequence()).WillOnce(Return(std::optional<std::size_t>(4)));

        WHEN("Deserialising into the mdspan")
        {
            THEN("A runtime_error is thrown")
            {
                REQUIRE_THROWS_AS(serialiser.deserialise(view), std::runtime_error);
            }
        }
    }

    GIVEN("A 2x2 mdspan target where the second row has a mismatched sequence length")
    {
        std::array<int, 4> buffer{10, 20, 30, 40};
        conf::md::mdspan view(buffer.data(), 2, 2);

        InSequence const seq;
        MockedReadSerialiser<> serialiser;
        EXPECT_CALL(serialiser.reader(), beginSequence()).WillOnce(Return(std::optional<std::size_t>(2)));
        EXPECT_CALL(serialiser.reader(), beginSequence()).WillOnce(Return(std::optional<std::size_t>(2)));
        EXPECT_CALL(serialiser.reader(), read(Matcher<int>(_))).WillOnce(Return(1));
        EXPECT_CALL(serialiser.reader(), read(Matcher<int>(_))).WillOnce(Return(2));
        EXPECT_CALL(serialiser.reader(), endSequence()).Times(1);
        EXPECT_CALL(serialiser.reader(), beginSequence()).WillOnce(Return(std::optional<std::size_t>(3)));

        WHEN("Deserialising into the mdspan")
        {
            THEN("A runtime_error is thrown after partially updating earlier rows")
            {
                REQUIRE_THROWS_AS(serialiser.deserialise(view), std::runtime_error);
                REQUIRE(buffer == std::array<int, 4>{1, 2, 30, 40});
            }
        }
    }
}

TEST_CASE("Verify deserialisation into mdspan with proxy reference accessor", "[morpheus.serialisation.mdspan.deserialise.proxy_accessor]")
{
    GIVEN("A 2x2 mdspan using an accessor that returns an assignable proxy by value")
    {
        std::array<int, 4> buffer{};
        conf::md::mdspan<int, conf::md::extents<std::size_t, 2, 2>, conf::md::layout_right, ProxyAccessor> view(buffer.data());

        THEN("Expect nested sequence reads to assign through the proxy reference")
        {
            InSequence const seq;
            MockedReadSerialiser<> serialiser;
            EXPECT_CALL(serialiser.reader(), beginSequence()).WillOnce(Return(std::optional<std::size_t>(2)));
            EXPECT_CALL(serialiser.reader(), beginSequence()).WillOnce(Return(std::optional<std::size_t>(2)));
            EXPECT_CALL(serialiser.reader(), read(Matcher<int>(_))).WillOnce(Return(11));
            EXPECT_CALL(serialiser.reader(), read(Matcher<int>(_))).WillOnce(Return(22));
            EXPECT_CALL(serialiser.reader(), endSequence()).Times(1);
            EXPECT_CALL(serialiser.reader(), beginSequence()).WillOnce(Return(std::optional<std::size_t>(2)));
            EXPECT_CALL(serialiser.reader(), read(Matcher<int>(_))).WillOnce(Return(33));
            EXPECT_CALL(serialiser.reader(), read(Matcher<int>(_))).WillOnce(Return(44));
            EXPECT_CALL(serialiser.reader(), endSequence()).Times(1);
            EXPECT_CALL(serialiser.reader(), endSequence()).Times(1);

            WHEN("Deserialising into the proxy-backed mdspan")
            {
                serialiser.deserialise(view);
                REQUIRE(buffer == std::array<int, 4>{11, 22, 33, 44});
            }
        }
    }
}

namespace
{

template <typename WriteSerialiserType, typename ReadSerialiserType>
void verifyMdspanRoundtrip()
{
    SECTION("Rank 0")
    {
        int src = 77;
        int dst = 0;
        conf::md::mdspan<int const, conf::md::extents<std::size_t>> const srcView(&src);
        conf::md::mdspan<int, conf::md::extents<std::size_t>> dstView(&dst);

        std::stringstream stream;
        {
            WriteSerialiserType writer(std::in_place, stream);
            writer.serialise(srcView);
        }
        {
            ReadSerialiserType reader(std::in_place, stream);
            reader.deserialise(dstView);
        }
        REQUIRE(dst == src);
    }

    SECTION("Rank 2 layout_right to layout_left")
    {
        std::array<int, 6> const srcData{1, 2, 3, 4, 5, 6};
        std::array<int, 6> dstData{};
        conf::md::mdspan<int const, conf::md::extents<std::size_t, 2, 3>, conf::md::layout_right> const srcView(srcData.data());
        conf::md::mdspan<int, conf::md::extents<std::size_t, 2, 3>, conf::md::layout_left> dstView(dstData.data());

        std::stringstream stream;
        {
            WriteSerialiserType writer(std::in_place, stream);
            writer.serialise(srcView);
        }
        {
            ReadSerialiserType reader(std::in_place, stream);
            reader.deserialise(dstView);
        }

        for (std::size_t r = 0; r < 2; ++r)
        {
            for (std::size_t c = 0; c < 3; ++c)
            {
                REQUIRE(dstView[r, c] == srcView[r, c]);
            }
        }
        REQUIRE(dstData == std::array<int, 6>{1, 4, 2, 5, 3, 6});
    }

    SECTION("Rank 2 strings")
    {
        std::vector<std::string> const srcData{"alpha", "beta", "gamma", "delta"};
        std::vector<std::string> dstData(4);
        conf::md::mdspan const srcView(srcData.data(), 2, 2);
        conf::md::mdspan dstView(dstData.data(), 2, 2);

        std::stringstream stream;
        {
            WriteSerialiserType writer(std::in_place, stream);
            writer.serialise(srcView);
        }
        {
            ReadSerialiserType reader(std::in_place, stream);
            reader.deserialise(dstView);
        }
        REQUIRE(dstData == srcData);
    }

    SECTION("Rank 3 dynamic extents")
    {
        std::array<int, 12> const srcData{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
        std::array<int, 12> dstData{};
        conf::md::mdspan const srcView(srcData.data(), 2, 3, 2);
        conf::md::mdspan dstView(dstData.data(), 2, 3, 2);

        std::stringstream stream;
        {
            WriteSerialiserType writer(std::in_place, stream);
            writer.serialise(srcView);
        }
        {
            ReadSerialiserType reader(std::in_place, stream);
            reader.deserialise(dstView);
        }
        REQUIRE(dstData == srcData);
    }
}

} // namespace

TEST_CASE("Verify mdspan roundtrip across all serialisation formats", "[morpheus.serialisation.mdspan.roundtrip]")
{
    SECTION("Binary")
    {
        verifyMdspanRoundtrip<BinaryWriteSerialiser, BinaryReadSerialiser>();
    }
    SECTION("Json")
    {
        verifyMdspanRoundtrip<JsonWriteSerialiser, JsonReadSerialiser>();
    }
    SECTION("Sexp")
    {
        verifyMdspanRoundtrip<SexpWriteSerialiser, SexpReadSerialiser>();
    }
    SECTION("Text")
    {
        verifyMdspanRoundtrip<TextWriteSerialiser, TextReadSerialiser>();
    }
    SECTION("Xml")
    {
        verifyMdspanRoundtrip<XmlWriteSerialiser, XmlReadSerialiser>();
    }
    SECTION("Yaml")
    {
        verifyMdspanRoundtrip<YamlWriteSerialiser, YamlReadSerialiser>();
    }
}

} // namespace morpheus::serialisation
