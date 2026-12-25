#include "morpheus/application/po/options.hpp"
#include "morpheus/application/version.hpp"
#include "morpheus/core/conformance/ranges.hpp"
#include "morpheus/logging.hpp"
#include "morpheus/redirect_stream.hpp"

#include <boost/core/null_deleter.hpp>
#include <boost/log/core.hpp>
#include <boost/log/sinks/sync_frontend.hpp>
#include <boost/log/sinks/text_ostream_backend.hpp>
#include <boost/program_options/options_description.hpp>
#include <boost/program_options/value_semantic.hpp>
#include <boost/smart_ptr/make_shared.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

namespace morpheus::application::po
{

namespace
{

struct Person
{
    std::string firstName;
    std::string surname;
    std::uint32_t age = 0;
    std::uint32_t yearOfBirth = 0;
    bool alive = false;

    void addOptions(boost::program_options::options_description& options)
    {
        namespace po = boost::program_options;
        // clang-format off
        options.add_options()
            ("first-name,f", po::value(&firstName)->required(), "The persons first name.")
            ("surname,s", po::value(&surname)->required(), "The persons surname.")
            ("age,a", po::value(&age)->required(), "The persons age.")
            ("year-of-birth,y", po::value(&yearOfBirth)->required(), "The persons year of birth.")
            ("alive,x", po::value(&alive)->required(), "Is the persons still alive.");
        // clang-format on
    }
};

auto captureOutput(conf::ranges::contiguous_range auto const& cliOptions, HelpDocumentation msgDetails, CustomProgramOptions auto&... options)
{
    RedirectStream const captureStream(std::cout);
    auto const result = parseProgramOptions(static_cast<int>(conf::ranges::size(cliOptions)), conf::ranges::data(cliOptions), msgDetails, options...);
    REQUIRE(result);

    auto const findOption = [stdOut = captureStream.getOutput()](std::string const optionText)
    {
        auto linesView = stdOut | conf::ranges::views::split('\n') |
                         conf::ranges::views::transform([](auto&& rng) { return std::string_view(&*rng.begin(), conf::ranges::distance(rng)); });

        return conf::ranges::find_if(linesView, [optionText](auto const line) { return line.contains(optionText); }) != linesView.end();
    };
    return findOption;
}

} // namespace

TEST_CASE_METHOD(LoggingFixture, "Ensure options parsing of native types works", "[morpheus.application.po.basic_types]")
{
    GIVEN("A type supporting addOptions")
    {
        Person person;

        WHEN("Parsing valid parameters")
        {
            std::array const cliOptions = {
                "dummyProgram.exe", "--first-name", "John", "--surname", "Doe", "--age", "42", "--year-of-birth", "1980", "--alive", "true"};
            auto const result = parseProgramOptions(cliOptions, HelpDocumentation{}, person);

            THEN("Expect no error results and valid values extracted")
            {
                REQUIRE(!result);
                REQUIRE(person.firstName == "John");
                REQUIRE(person.surname == "Doe");
                REQUIRE(person.age == 42);
                REQUIRE(person.yearOfBirth == 1980);
                REQUIRE(person.alive == true);
            }
        }
        WHEN("Parsing invalid parameters because the first parameter is not a program name")
        {
            std::array const cliOptions = {"--first-name", "John", "--surname", "Doe", "--age", "42", "--year-of-birth", "1980", "--alive", "true"};
            // RedirectStream captureErrors(std::cerr); Capture error logging
            auto const result = parseProgramOptions(cliOptions, HelpDocumentation{}, person);
            THEN("Expect no error results and valid values extracted")
            {
                REQUIRE(result);
            }
        }
        WHEN("Requesting the help text is displayed")
        {
            std::array const cliOptions = {"dummyProgram.exe", "-h"};
            auto const findOption = captureOutput(cliOptions, HelpDocumentation{}, person);
            THEN("Expect output to be successfully prints to screen")
            {
                REQUIRE(findOption("--help"));
                REQUIRE(findOption("--first-name"));
                REQUIRE(findOption("--surname"));
                REQUIRE(findOption("--age"));
                REQUIRE(findOption("--year-of-birth"));
                REQUIRE(findOption("--alive"));
            }
        }
        WHEN("Requesting the help text is displayed when providing a version")
        {
            std::array const cliOptions = {"dummyProgram.exe", "-h"};
            HelpDocumentation helpWithVersion;
            helpWithVersion.version = Version{1, 0, 0};
            auto const findOption = captureOutput(cliOptions, helpWithVersion, person);
            THEN("Expect output to be successfully prints to screen with version option")
            {
                REQUIRE(findOption("--help"));
                REQUIRE(findOption("--version"));
                REQUIRE(findOption("--first-name"));
                REQUIRE(findOption("--surname"));
                REQUIRE(findOption("--age"));
                REQUIRE(findOption("--year-of-birth"));
                REQUIRE(findOption("--alive"));
            }
        }
        WHEN("Requesting the help text is displayed with multiple options objects")
        {
            std::array const cliOptions = {"dummyProgram.exe", "-h"};

            struct Extra
            {
                std::string extra;

                void addOptions(boost::program_options::options_description& options)
                {
                    namespace po = boost::program_options;
                    // clang-format off
                    options.add_options()
                        ("extra,e", po::value(&extra)->required(), "An extra field to add to the configuration.");
                    // clang-format on
                }
            } extra;

            auto const findOption = captureOutput(cliOptions, HelpDocumentation{}, person, extra);

            THEN("Expect output to be successfully prints to screen with extra parameter")
            {
                REQUIRE(findOption("--help"));
                REQUIRE(findOption("--first-name"));
                REQUIRE(findOption("--surname"));
                REQUIRE(findOption("--age"));
                REQUIRE(findOption("--year-of-birth"));
                REQUIRE(findOption("--alive"));
                REQUIRE(findOption("--extra"));
            }
        }
    }
}

TEST_CASE("Ensure error logging handles unrecognised options and Boost placeholders safely", "[morpheus.application.po.error_logging]")
{
    using TextSink = boost::log::sinks::synchronous_sink<boost::log::sinks::text_ostream_backend>;

    struct ScopedLogCapture
    {
        std::ostringstream stream;
        boost::shared_ptr<TextSink> sink;

        ScopedLogCapture()
        {
            auto backend = boost::make_shared<boost::log::sinks::text_ostream_backend>();
            backend->add_stream(boost::shared_ptr<std::ostream>(&stream, boost::null_deleter{}));
            backend->auto_flush(true);
            sink = boost::make_shared<TextSink>(backend);
            boost::log::core::get()->add_sink(sink);
        }

        ~ScopedLogCapture() { boost::log::core::get()->remove_sink(sink); }

        [[nodiscard]] std::string output() const { return stream.str(); }
    };

    Person person;

    SECTION("Normal unrecognised option formats the full Boost error message")
    {
        ScopedLogCapture captureLog;
        std::array const cliOptions = {"dummyProgram.exe", "--unknown-option"};
        auto const result = parseProgramOptions(cliOptions, HelpDocumentation{}, person);
        REQUIRE(result == 1);
        auto const logOutput = captureLog.output();
        REQUIRE(logOutput.contains("--unknown-option"));
        REQUIRE_FALSE(logOutput.contains("%canonical_option%"));
    }

    SECTION("Unrecognised option with Boost placeholder avoids replace_token infinite loop")
    {
        ScopedLogCapture captureLog;
        std::array const cliOptions = {"dummyProgram.exe", "-%original_token%"};
        auto const result = parseProgramOptions(cliOptions, HelpDocumentation{}, person);
        REQUIRE(result == 1);
        auto const logOutput = captureLog.output();
        REQUIRE(logOutput.contains("%canonical_option%"));
    }
}

} // namespace morpheus::application::po
