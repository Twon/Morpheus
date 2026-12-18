#include "morpheus/application/po/adapters/fn/optional.hpp"  // IWYU pragma: keep
#include "morpheus/application/po/adapters/std/optional.hpp" // IWYU pragma: keep
#include "morpheus/application/po/options.hpp"
#include "morpheus/application/version.hpp"
#include "morpheus/logging.hpp"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <fn/optional.hpp>

#include <boost/program_options/options_description.hpp>
#include <boost/program_options/value_semantic.hpp>

#include <array>
#include <optional>
#include <string>

namespace morpheus::application::po
{

template <typename OptionalType>
struct OptionalConfig
{
    OptionalType text;

    void addOptions(boost::program_options::options_description& options)
    {
        namespace po = boost::program_options;
        // clang-format off
        options.add_options()
            ("text", po::value(&text), "The optional text value");
        // clang-format on
    }
};

template <typename>
struct OptionalLoggingFixture : LoggingFixture
{
};

TEMPLATE_TEST_CASE_METHOD(OptionalLoggingFixture,
                          "Test parsing of optional-like wrapped type",
                          "[morpheus.application.po.adapters.optional]",
                          std::optional<std::string>,
                          fn::optional<std::string>)
{
    SECTION("Ensure unspecified value is null")
    {
        std::array cliOptions = {"dummyProgram.exe", "--text"};
        OptionalConfig<TestType> options{};
        auto const result = parseProgramOptions(cliOptions, HelpDocumentation{}, options);
        REQUIRE(result);
        REQUIRE(!options.text);
    }
    SECTION("Ensure valid value parse correctly")
    {
        std::array cliOptions = {"dummyProgram.exe", "--text", "valid"};
        OptionalConfig<TestType> options{};
        auto const result = parseProgramOptions(cliOptions, HelpDocumentation{}, options);
        REQUIRE(!result);
        REQUIRE(*options.text == "valid");
    }
}

} // namespace morpheus::application::po
