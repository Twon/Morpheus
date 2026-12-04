#include "morpheus/core/concurrency/generator.hpp"
#include "morpheus/core/conformance/ranges.hpp"
#include "morpheus/core/containers/ranges/to.hpp"
#include "morpheus/core/containers/unordered_dense.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <deque>
#include <forward_list>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <queue>
#include <set>
#include <stack>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace morpheus::containers::ranges
{

namespace
{

enum class ConstructPath
{
    None,
    DirectRange,
    FromRangeTag,
    IteratorPair,
    DefaultAndEmplaceBack,
    DefaultAndPushBack,
    DefaultAndEmplaceHint,
    DefaultAndInsert
};

struct DirectRangeContainer
{
    using value_type = int;

    ConstructPath path = ConstructPath::None;
    std::vector<int> values;

    DirectRangeContainer() = default;

    template <conf::ranges::input_range R>
    explicit DirectRangeContainer(R&& r)
        : path(ConstructPath::DirectRange)
    {
        for (auto&& v : r)
        {
            values.push_back(static_cast<int>(v));
        }
    }

    [[nodiscard]] std::vector<int>::const_iterator begin() const noexcept { return values.begin(); }
    [[nodiscard]] std::vector<int>::const_iterator end() const noexcept { return values.end(); }
};

#if (defined(__cpp_lib_ranges_to_container) && (__cpp_lib_ranges_to_container >= 202202L)) || \
    (defined(__cpp_lib_containers_ranges) && (__cpp_lib_containers_ranges >= 202202L))
struct FromRangeContainer
{
    using value_type = int;

    ConstructPath path = ConstructPath::None;
    std::vector<int> values;

    template <conf::ranges::input_range R>
    FromRangeContainer(std::from_range_t, R&& r)
        : path(ConstructPath::FromRangeTag)
    {
        for (auto&& v : r)
        {
            values.push_back(static_cast<int>(v));
        }
    }

    template <typename Iter>
    FromRangeContainer(Iter first, Iter last)
        : path(ConstructPath::IteratorPair)
        , values(first, last)
    {}

    [[nodiscard]] std::vector<int>::const_iterator begin() const noexcept { return values.begin(); }
    [[nodiscard]] std::vector<int>::const_iterator end() const noexcept { return values.end(); }
};
#endif

struct IteratorPairOrEmplaceBackContainer
{
    using value_type = int;
    using size_type = std::size_t;

    ConstructPath path = ConstructPath::None;
    bool reserved = false;
    std::size_t reservedCapacity = 0;
    std::vector<int> values;

    IteratorPairOrEmplaceBackContainer() = default;

    template <typename Iter>
    IteratorPairOrEmplaceBackContainer(Iter first, Iter last)
        : path(ConstructPath::IteratorPair)
        , values(first, last)
    {}

    void reserve(size_type n)
    {
        reserved = true;
        reservedCapacity = n;
        values.reserve(n);
    }

    [[nodiscard]] size_type size() const noexcept { return values.size(); }
    [[nodiscard]] size_type capacity() const noexcept { return values.capacity(); }
    [[nodiscard]] size_type max_size() const noexcept { return values.max_size(); }

    void emplace_back(int v)
    {
        path = ConstructPath::DefaultAndEmplaceBack;
        values.emplace_back(v);
    }

    [[nodiscard]] std::vector<int>::const_iterator begin() const noexcept { return values.begin(); }
    [[nodiscard]] std::vector<int>::const_iterator end() const noexcept { return values.end(); }
};

struct PushBackOnlyContainer
{
    using value_type = int;

    ConstructPath path = ConstructPath::None;
    std::vector<int> values;

    void push_back(int v)
    {
        path = ConstructPath::DefaultAndPushBack;
        values.push_back(v);
    }

    [[nodiscard]] std::vector<int>::const_iterator begin() const noexcept { return values.begin(); }
    [[nodiscard]] std::vector<int>::const_iterator end() const noexcept { return values.end(); }
};

struct EmplaceHintOnlyContainer
{
    using value_type = int;

    ConstructPath path = ConstructPath::None;
    std::vector<int> values;

    auto emplace_hint(std::vector<int>::const_iterator pos, int v)
    {
        path = ConstructPath::DefaultAndEmplaceHint;
        return values.emplace(pos, v);
    }

    [[nodiscard]] std::vector<int>::const_iterator begin() const noexcept { return values.begin(); }
    [[nodiscard]] std::vector<int>::const_iterator end() const noexcept { return values.end(); }
};

struct InsertOnlyContainer
{
    using value_type = int;

    ConstructPath path = ConstructPath::None;
    std::vector<int> values;

    auto insert(std::vector<int>::const_iterator pos, int v)
    {
        path = ConstructPath::DefaultAndInsert;
        return values.insert(pos, v);
    }

    [[nodiscard]] std::vector<int>::const_iterator begin() const noexcept { return values.begin(); }
    [[nodiscard]] std::vector<int>::const_iterator end() const noexcept { return values.end(); }
};

struct MoveOnlyArgContainer
{
    using value_type = int;

    std::unique_ptr<int> tag;
    std::vector<int> values;

    explicit MoveOnlyArgContainer(std::unique_ptr<int> tag_)
        : tag(std::move(tag_))
    {}

    void emplace_back(int v) { values.emplace_back(v); }

    [[nodiscard]] std::vector<int>::const_iterator begin() const noexcept { return values.begin(); }
    [[nodiscard]] std::vector<int>::const_iterator end() const noexcept { return values.end(); }
};

struct ForwardCategoryTracker
{
    enum class Category
    {
        LValue,
        ConstLValue,
        RValue,
        ConstRValue
    };

    struct Marker
    {};

    struct Container
    {
        using value_type = int;

        Category category = Category::LValue;
        std::vector<int> values;

        explicit Container(Marker&)
            : category(Category::LValue)
        {}
        explicit Container(Marker const&)
            : category(Category::ConstLValue)
        {}
        explicit Container(Marker&&)
            : category(Category::RValue)
        {}
        explicit Container(Marker const&&)
            : category(Category::ConstRValue)
        {}

        void emplace_back(int v) { values.emplace_back(v); }

        [[nodiscard]] std::vector<int>::const_iterator begin() const noexcept { return values.begin(); }
        [[nodiscard]] std::vector<int>::const_iterator end() const noexcept { return values.end(); }
    };
};

template <typename T>
struct TrackingAllocator
{
    using value_type = T;

    int id = 0;

    explicit TrackingAllocator(int id_ = 0) noexcept
        : id(id_)
    {}

    template <typename U>
    TrackingAllocator(TrackingAllocator<U> const& other) noexcept
        : id(other.id)
    {}

    [[nodiscard]] T* allocate(std::size_t n) { return std::allocator<T>{}.allocate(n); }
    void deallocate(T* p, std::size_t n) noexcept { std::allocator<T>{}.deallocate(p, n); }

    template <typename U>
    bool operator==(TrackingAllocator<U> const& other) const noexcept
    {
        return id == other.id;
    }
};

template <typename T>
struct IterDeducedContainer
{
    using value_type = T;

    std::vector<T> values;

    template <typename Iter>
    IterDeducedContainer(Iter first, Iter last)
        : values(first, last)
    {}

    [[nodiscard]] typename std::vector<T>::const_iterator begin() const noexcept { return values.begin(); }
    [[nodiscard]] typename std::vector<T>::const_iterator end() const noexcept { return values.end(); }
};

template <typename Iter>
IterDeducedContainer(Iter, Iter) -> IterDeducedContainer<typename std::iterator_traits<Iter>::value_type>;

struct NonCommonSentinel
{
    int const* ptr = nullptr;

    friend constexpr bool operator==(int const* it, NonCommonSentinel sent) noexcept { return it == sent.ptr; }
};

concurrency::Generator<int> generateInts(int count)
{
    for (int i = 1; i <= count; ++i)
    {
        co_yield i;
    }
}

concurrency::Generator<char> generateChars(std::string_view text)
{
    for (char const ch : text)
    {
        co_yield ch;
    }
}

concurrency::Generator<std::pair<int, std::string>> generatePairs()
{
    co_yield std::pair<int, std::string>{1, "one"};
    co_yield std::pair<int, std::string>{2, "two"};
    co_yield std::pair<int, std::string>{3, "three"};
}

concurrency::Generator<std::vector<int>> generateNestedVectors()
{
    co_yield std::vector<int>{1, 2};
    co_yield std::vector<int>{3, 4, 5};
}

} // namespace

TEST_CASE("Direct ranges::to conversion into standard containers", "[morpheus.core.containers.ranges.to.direct]")
{
    std::array<int, 5> const source{1, 2, 3, 4, 5};

    SECTION("Sequence containers")
    {
        auto const vec = to<std::vector<int>>(source);
        REQUIRE(vec == std::vector<int>{1, 2, 3, 4, 5});

        auto const deq = to<std::deque<int>>(source);
        REQUIRE(deq == std::deque<int>{1, 2, 3, 4, 5});

        auto const lst = to<std::list<int>>(source);
        REQUIRE(lst == std::list<int>{1, 2, 3, 4, 5});

        auto const flst = to<std::forward_list<int>>(source);
        REQUIRE(flst == std::forward_list<int>{1, 2, 3, 4, 5});

        std::array<char, 5> const chars{'h', 'e', 'l', 'l', 'o'};
        auto const str = to<std::string>(chars);
        REQUIRE(str == "hello");
    }

    SECTION("Element type conversion")
    {
        auto const doubles = to<std::vector<double>>(source);
        REQUIRE(doubles == std::vector<double>{1.0, 2.0, 3.0, 4.0, 5.0});
    }

    SECTION("Empty ranges")
    {
        std::vector<int> const empty;
        REQUIRE(to<std::list<int>>(empty).empty());
        REQUIRE(to<std::set<int>>(empty).empty());
    }

    SECTION("Associative and unordered containers")
    {
        auto const orderedSet = to<std::set<int>>(source);
        REQUIRE(orderedSet == std::set<int>{1, 2, 3, 4, 5});

        auto const multiSet = to<std::multiset<int>>(std::array<int, 4>{2, 1, 2, 3});
        REQUIRE(multiSet == std::multiset<int>{1, 2, 2, 3});

        auto const unorderedSet = to<std::unordered_set<int>>(source);
        REQUIRE(unorderedSet == std::unordered_set<int>{1, 2, 3, 4, 5});

        auto const denseSet = to<UnorderedDenseSet<int>>(source);
        REQUIRE(denseSet.size() == 5);
        for (int const v : source)
        {
            REQUIRE(denseSet.contains(v));
        }

        std::vector<std::pair<int, std::string>> const pairs{
            {1,   "one"},
            {2,   "two"},
            {3, "three"}
        };

        auto const orderedMap = to<std::map<int, std::string>>(pairs);
        REQUIRE(orderedMap == std::map<int, std::string>{
                                  {1,   "one"},
                                  {2,   "two"},
                                  {3, "three"}
        });

        auto const unorderedMap = to<std::unordered_map<int, std::string>>(pairs);
        REQUIRE(unorderedMap == std::unordered_map<int, std::string>{
                                    {1,   "one"},
                                    {2,   "two"},
                                    {3, "three"}
        });

        auto const denseMap = to<UnorderedDenseMap<int, std::string>>(pairs);
        REQUIRE(denseMap.size() == 3);
        REQUIRE(denseMap.at(1) == "one");
        REQUIRE(denseMap.at(2) == "two");
        REQUIRE(denseMap.at(3) == "three");
    }

    SECTION("Non-range container adaptors")
    {
        auto pq = to<std::priority_queue<int>>(source);
        REQUIRE(pq.size() == 5);
        REQUIRE(pq.top() == 5);

        std::deque<int> const dq{10, 20, 30};
        auto stk = to<std::stack<int>>(dq);
        REQUIRE(stk.size() == 3);
        REQUIRE(stk.top() == 30);
    }
}

TEST_CASE("ranges::to handles non-common input ranges and generators (LWG 4121)", "[morpheus.core.containers.ranges.to.non_common]")
{
    SECTION("Sequence containers from generator")
    {
        REQUIRE(to<std::vector<int>>(generateInts(4)) == std::vector<int>{1, 2, 3, 4});
        REQUIRE(to<std::deque<int>>(generateInts(4)) == std::deque<int>{1, 2, 3, 4});
        REQUIRE(to<std::list<int>>(generateInts(4)) == std::list<int>{1, 2, 3, 4});
        REQUIRE(to<std::string>(generateChars("morpheus")) == "morpheus");
    }

    SECTION("Associative and unordered containers from generator")
    {
        REQUIRE(to<std::set<int>>(generateInts(4)) == std::set<int>{1, 2, 3, 4});
        REQUIRE(to<std::unordered_set<int>>(generateInts(4)) == std::unordered_set<int>{1, 2, 3, 4});
        REQUIRE(to<std::map<int, std::string>>(generatePairs()) == std::map<int, std::string>{
                                                                       {1,   "one"},
                                                                       {2,   "two"},
                                                                       {3, "three"}
        });
        REQUIRE(to<std::unordered_map<int, std::string>>(generatePairs()) == std::unordered_map<int, std::string>{
                                                                                 {1,   "one"},
                                                                                 {2,   "two"},
                                                                                 {3, "three"}
        });

        auto const denseMap = to<UnorderedDenseMap<int, std::string>>(generatePairs());
        REQUIRE(denseMap.size() == 3);
        REQUIRE(denseMap.at(2) == "two");
    }

    SECTION("Infinite view truncated with take into associative container")
    {
        auto const s = conf::ranges::views::iota(1) | conf::ranges::views::take(5) | to<std::set<int>>();
        REQUIRE(s == std::set<int>{1, 2, 3, 4, 5});
    }
}

TEST_CASE("ranges::to selects construction strategies in P1206R7 priority order", "[morpheus.core.containers.ranges.to.priority]")
{
    std::array<int, 3> const commonSource{10, 20, 30};

    SECTION("Direct range constructor takes precedence")
    {
        auto const result = to<DirectRangeContainer>(commonSource);
        REQUIRE(result.path == ConstructPath::DirectRange);
        REQUIRE(conf::ranges::equal(result, commonSource));
    }

#if (defined(__cpp_lib_ranges_to_container) && (__cpp_lib_ranges_to_container >= 202202L)) || \
    (defined(__cpp_lib_containers_ranges) && (__cpp_lib_containers_ranges >= 202202L))
    SECTION("from_range_t constructor takes precedence over iterator pair")
    {
        auto const result = to<FromRangeContainer>(commonSource);
        REQUIRE(result.path == ConstructPath::FromRangeTag);
        REQUIRE(conf::ranges::equal(result, commonSource));
    }
#endif

    SECTION("Iterator-pair constructor is used for common Cpp17InputIterator ranges")
    {
        auto const result = to<IteratorPairOrEmplaceBackContainer>(commonSource);
        REQUIRE(result.path == ConstructPath::IteratorPair);
        REQUIRE(conf::ranges::equal(result, commonSource));
    }

    SECTION("Default-construct + reserve + emplace_back is used for non-common sized ranges")
    {
        std::array<int, 4> const sizedSource{1, 2, 3, 4};
        auto const view = conf::ranges::subrange(sizedSource.data(), NonCommonSentinel{sizedSource.data() + sizedSource.size()}, sizedSource.size());
        STATIC_REQUIRE(conf::ranges::sized_range<decltype(view)>);
        STATIC_REQUIRE(!conf::ranges::common_range<decltype(view)>);

        auto const result = ranges::to<IteratorPairOrEmplaceBackContainer>(view);
        REQUIRE(result.path == ConstructPath::DefaultAndEmplaceBack);
        REQUIRE(result.reserved);
        REQUIRE(result.reservedCapacity == 4);
        REQUIRE(result.size() == 4);
        REQUIRE(result.capacity() >= 4);
        REQUIRE(result.max_size() >= 4);
        REQUIRE(conf::ranges::equal(result, sizedSource));
    }

    SECTION("Default-construct + emplace_back without reserve for unsized non-common ranges")
    {
        auto const result = to<IteratorPairOrEmplaceBackContainer>(generateInts(3));
        REQUIRE(result.path == ConstructPath::DefaultAndEmplaceBack);
        REQUIRE_FALSE(result.reserved);
        REQUIRE(conf::ranges::equal(result, std::array<int, 3>{1, 2, 3}));
    }

    SECTION("Fallback insertion order: push_back, emplace_hint, insert")
    {
        auto const pb = to<PushBackOnlyContainer>(commonSource);
        REQUIRE(pb.path == ConstructPath::DefaultAndPushBack);
        REQUIRE(conf::ranges::equal(pb, commonSource));

        auto const eh = to<EmplaceHintOnlyContainer>(commonSource);
        REQUIRE(eh.path == ConstructPath::DefaultAndEmplaceHint);
        REQUIRE(conf::ranges::equal(eh, commonSource));

        auto const ins = to<InsertOnlyContainer>(commonSource);
        REQUIRE(ins.path == ConstructPath::DefaultAndInsert);
        REQUIRE(conf::ranges::equal(ins, commonSource));
    }

    SECTION("Move-only elements via move_iterator subrange")
    {
        std::vector<std::unique_ptr<int>> src;
        src.push_back(std::make_unique<int>(7));
        src.push_back(std::make_unique<int>(11));

        auto movedView = conf::ranges::subrange(std::make_move_iterator(src.begin()), std::make_move_iterator(src.end()));
        auto const dst = ranges::to<std::list<std::unique_ptr<int>>>(movedView);
        REQUIRE(dst.size() == 2);
        REQUIRE(*dst.front() == 7);
        REQUIRE(*dst.back() == 11);
    }
}

TEST_CASE("ranges::to forwards extra constructor arguments", "[morpheus.core.containers.ranges.to.args]")
{
    std::array<int, 4> const source{3, 1, 4, 2};

    SECTION("Custom comparator")
    {
        auto const descSet = to<std::set<int, std::greater<>>>(source, std::greater<>{});
        REQUIRE(std::vector<int>(descSet.begin(), descSet.end()) == std::vector<int>{4, 3, 2, 1});
    }

    SECTION("Custom stateful allocator")
    {
        TrackingAllocator<int> const alloc(77);

        auto const vec = to<std::vector<int, TrackingAllocator<int>>>(source, alloc);
        REQUIRE(vec.get_allocator() == alloc);
        REQUIRE(vec.get_allocator().id == 77);
        REQUIRE(std::vector<int>(vec.begin(), vec.end()) == std::vector<int>{3, 1, 4, 2});
    }

    SECTION("Move-only extra argument via rvalue pipe closure")
    {
        auto const result = source | to<MoveOnlyArgContainer>(std::make_unique<int>(42));
        REQUIRE(result.tag != nullptr);
        REQUIRE(*result.tag == 42);
        REQUIRE(conf::ranges::equal(result, source));
    }
}

TEST_CASE("ranges::to supports CTAD with template template parameters", "[morpheus.core.containers.ranges.to.ctad]")
{
    std::array<int, 4> const source{4, 1, 3, 2};

    SECTION("Direct CTAD calls")
    {
        std::vector<int> const vecSource{4, 1, 3, 2};
        auto const copiedVec = to<std::vector>(vecSource);
        STATIC_REQUIRE(std::same_as<std::remove_const_t<decltype(copiedVec)>, std::vector<int>>);
        REQUIRE(copiedVec == vecSource);

        auto const vec = to<std::vector>(source);
        STATIC_REQUIRE(std::same_as<std::remove_const_t<decltype(vec)>, std::vector<int>>);
        REQUIRE(vec == std::vector<int>{4, 1, 3, 2});

        auto const iterDeduced = to<IterDeducedContainer>(source);
        STATIC_REQUIRE(std::same_as<std::remove_const_t<decltype(iterDeduced)>, IterDeducedContainer<int>>);
        REQUIRE(conf::ranges::equal(iterDeduced, source));

        auto const lst = ranges::to<std::list>(conf::ranges::views::iota(1, 5));
        STATIC_REQUIRE(std::same_as<std::remove_const_t<decltype(lst)>, std::list<int>>);
        REQUIRE(lst == std::list<int>{1, 2, 3, 4});

        auto const descSet = to<std::set>(source, std::greater<>{});
        STATIC_REQUIRE(std::same_as<std::remove_const_t<decltype(descSet)>, std::set<int, std::greater<>>>);
        REQUIRE(std::vector<int>(descSet.begin(), descSet.end()) == std::vector<int>{4, 3, 2, 1});

        auto const m = to<std::map>(generatePairs());
        STATIC_REQUIRE(std::same_as<std::remove_const_t<decltype(m)>, std::map<int, std::string>>);
        REQUIRE(m == std::map<int, std::string>{
                         {1,   "one"},
                         {2,   "two"},
                         {3, "three"}
        });
    }

    SECTION("Piped CTAD calls across closure value categories")
    {
        auto const doubled = source | conf::ranges::views::transform([](int const x) { return x * 2; }) | to<std::vector>();
        STATIC_REQUIRE(std::same_as<std::remove_const_t<decltype(doubled)>, std::vector<int>>);
        REQUIRE(doubled == std::vector<int>{8, 2, 6, 4});

        auto const descSet = source | to<std::set>(std::greater<>{});
        STATIC_REQUIRE(std::same_as<std::remove_const_t<decltype(descSet)>, std::set<int, std::greater<>>>);
        REQUIRE(std::vector<int>(descSet.begin(), descSet.end()) == std::vector<int>{4, 3, 2, 1});

        auto mutableClosure = to<std::vector>();
        REQUIRE((source | mutableClosure) == std::vector<int>{4, 1, 3, 2});

        auto const& constClosure = mutableClosure;
        REQUIRE((source | constClosure) == std::vector<int>{4, 1, 3, 2});

        auto const constClosure2 = to<std::vector>();
        REQUIRE((source | std::move(constClosure2)) == std::vector<int>{4, 1, 3, 2});
    }
}

TEST_CASE("ranges::to performs recursive nested range conversions (LWG 3984)", "[morpheus.core.containers.ranges.to.nested]")
{
    SECTION("Nested containers with element conversion")
    {
        std::vector<std::vector<int>> const nested{
            {1, 2},
            {3, 4, 5}
        };
        auto const converted = to<std::list<std::deque<double>>>(nested);

        std::list<std::deque<double>> const expected{
            {1.0, 2.0},
            {3.0, 4.0, 5.0}
        };
        REQUIRE(converted == expected);
    }

    SECTION("Explicitly convertible inner range (string_view to string)")
    {
        std::vector<std::string_view> const views{"alpha", "beta", "gamma"};
        auto const strings = to<std::vector<std::string>>(views);
        REQUIRE(strings == std::vector<std::string>{"alpha", "beta", "gamma"});
    }

    SECTION("views::split piped into vector<string>")
    {
        std::string_view const text = "one two three";
        auto const words = text | conf::ranges::views::split(' ') | to<std::vector<std::string>>();
        REQUIRE(words == std::vector<std::string>{"one", "two", "three"});
    }

    SECTION("Move-only nested generator (LWG 3984 ref_view fix)")
    {
        auto const converted = to<std::vector<std::list<int>>>(generateNestedVectors());
        std::vector<std::list<int>> const expected{
            {1, 2},
            {3, 4, 5}
        };
        REQUIRE(converted == expected);
    }
}

TEST_CASE("ranges::to adaptor closure value categories and composition", "[morpheus.core.containers.ranges.to.closure]")
{
    std::array<int, 3> const source{1, 2, 3};

    SECTION("Reusable closure with pipe and call syntax")
    {
        auto const toVec = to<std::vector<int>>();
        REQUIRE((source | toVec) == std::vector<int>{1, 2, 3});
        REQUIRE(toVec(source) == std::vector<int>{1, 2, 3});
    }

    SECTION("Value category forwarding of bound arguments")
    {
        using Category = ForwardCategoryTracker::Category;
        using Container = ForwardCategoryTracker::Container;
        using Marker = ForwardCategoryTracker::Marker;

        auto closure = to<Container>(Marker{});
        auto const lvalueResult = source | closure;
        REQUIRE(lvalueResult.category == Category::LValue);
        REQUIRE(conf::ranges::equal(lvalueResult, source));

        auto const& constClosure = closure;
        REQUIRE((source | constClosure).category == Category::ConstLValue);

        REQUIRE((source | std::move(closure)).category == Category::RValue);

        auto const constClosure2 = to<Container>(Marker{});
        REQUIRE((source | std::move(constClosure2)).category == Category::ConstRValue);
    }

    SECTION("Composing ranges::to closures across value categories")
    {
        auto mutablePipe = to<std::vector<int>>() | to<std::list<int>>();
        REQUIRE((source | mutablePipe) == std::list<int>{1, 2, 3});

        auto const& constPipe = mutablePipe;
        REQUIRE((source | constPipe) == std::list<int>{1, 2, 3});

        REQUIRE((source | std::move(mutablePipe)) == std::list<int>{1, 2, 3});

        auto const constPipe2 = to<std::vector<int>>() | to<std::list<int>>();
        REQUIRE((source | std::move(constPipe2)) == std::list<int>{1, 2, 3});
    }

#if defined(__cpp_lib_ranges) && (__cpp_lib_ranges >= 202202L) && (!defined(_LIBCPP_VERSION) || (_LIBCPP_VERSION >= 190000)) && \
    (!defined(_GLIBCXX_RELEASE) || (_GLIBCXX_RELEASE >= 14))
    SECTION("Composing standard range adaptor with ranges::to closure")
    {
        auto const pipeline = conf::ranges::views::transform([](int const x) { return x + 10; }) | to<std::vector<int>>();
        REQUIRE((source | pipeline) == std::vector<int>{11, 12, 13});
    }
#endif
}

#if defined(__cpp_lib_constexpr_vector) && (__cpp_lib_constexpr_vector >= 201907L)
TEST_CASE("ranges::to supports constexpr evaluation", "[morpheus.core.containers.ranges.to.constexpr]")
{
    constexpr bool directResult = []()
    {
        std::array<int, 4> const arr{1, 2, 3, 4};
        auto const vec = to<std::vector<int>>(arr);
        return vec.size() == 4 && vec[0] == 1 && vec[3] == 4;
    }();
    STATIC_REQUIRE(directResult);

    constexpr bool pipedResult = []()
    {
        auto const vec = conf::ranges::views::iota(1, 5) | conf::ranges::views::transform([](int const x) { return x * 3; }) | to<std::vector>();
        return vec.size() == 4 && vec[0] == 3 && vec[3] == 12;
    }();
    STATIC_REQUIRE(pipedResult);
}
#endif

} // namespace morpheus::containers::ranges
