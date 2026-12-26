#include "morpheus/application/version.hpp"
#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/conformance/scan.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(std::uint8_t const* data, std::size_t size)
{
    std::string_view const input(reinterpret_cast<char const*>(data), size);

    if (auto result = morpheus::conf::scan::scan<morpheus::application::Version>(input, "{}"))
    {
        auto const [version] = result->values();
        [[maybe_unused]] auto const formatted = morpheus::conf::fmt::format("{}", version);
    }

    return 0;
}
