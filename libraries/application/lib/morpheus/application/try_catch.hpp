#pragma once

#include <morpheus/core/conformance/stacktrace.hpp>

#include <boost/log/trivial.hpp>

#include <concepts>
#include <exception>
#include <ostream>

namespace morpheus::application
{

///
/// \param[in] f
void tryCatch(std::invocable auto f)
{
    try
    {
        f();
    }
    catch (std::exception const& ex)
    {
        BOOST_LOG_TRIVIAL(error) << "Exception caught: " << ex.what() << std::endl << MORPHEUS_CURRENT_STACKTRACE;
    }
    catch (...)
    {
        BOOST_LOG_TRIVIAL(error) << "Unknown exception!\n" << MORPHEUS_CURRENT_STACKTRACE;
    }
}

} // namespace morpheus::application
