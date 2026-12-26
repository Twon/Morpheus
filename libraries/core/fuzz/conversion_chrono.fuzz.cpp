#include "morpheus/core/conversion/adapters/std/chrono.hpp"
#include "morpheus/core/conversion/string.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(std::uint8_t const* data, std::size_t size)
{
    std::string_view const input(reinterpret_cast<char const*>(data), size);

    [[maybe_unused]] auto const ns = morpheus::conversion::fromString<std::chrono::nanoseconds>(input);
    [[maybe_unused]] auto const us = morpheus::conversion::fromString<std::chrono::microseconds>(input);
    [[maybe_unused]] auto const ms = morpheus::conversion::fromString<std::chrono::milliseconds>(input);
    [[maybe_unused]] auto const s = morpheus::conversion::fromString<std::chrono::seconds>(input);
    [[maybe_unused]] auto const min = morpheus::conversion::fromString<std::chrono::minutes>(input);
    [[maybe_unused]] auto const h = morpheus::conversion::fromString<std::chrono::hours>(input);
    [[maybe_unused]] auto const d = morpheus::conversion::fromString<std::chrono::days>(input);
    [[maybe_unused]] auto const w = morpheus::conversion::fromString<std::chrono::weeks>(input);
    [[maybe_unused]] auto const m = morpheus::conversion::fromString<std::chrono::months>(input);
    [[maybe_unused]] auto const y = morpheus::conversion::fromString<std::chrono::years>(input);

    return 0;
}
