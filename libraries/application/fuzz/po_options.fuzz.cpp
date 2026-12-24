#include "morpheus/application/po/config.hpp"
#include "morpheus/application/po/options.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(std::uint8_t const* data, std::size_t size)
{
    constexpr std::size_t maxTokens = 32;

    std::vector<std::string> storage;
    storage.emplace_back("morpheus_fuzz");

    std::size_t start = 0;
    for (std::size_t i = 0; i <= size && storage.size() < maxTokens; ++i)
    {
        if (i == size || data[i] == 0)
        {
            if (i > start)
            {
                storage.emplace_back(reinterpret_cast<char const*>(data + start), i - start);
            }
            start = i + 1;
        }
    }

    std::vector<char const*> argv;
    argv.reserve(storage.size());
    for (auto const& token : storage)
    {
        argv.push_back(token.c_str());
    }

    try
    {
        morpheus::application::po::Config config;
        [[maybe_unused]] auto const result = morpheus::application::po::parseProgramOptions(argv, morpheus::application::po::HelpDocumentation{}, config);
    }
    catch (std::exception const&)
    {
        // Expected on invalid command-line arguments or option values.
    }

    return 0;
}
