#pragma once

#include <boost/any.hpp>
#include <boost/program_options.hpp>
#include <fn/optional.hpp>

#include <string>
#include <vector>

namespace boost
{

template <class T, class CharType>
void validate(boost::any& v, std::vector<std::basic_string<CharType>> const& values, fn::optional<T>*, int)
{
    namespace po = boost::program_options;
    po::validators::check_first_occurrence(v);
    po::validators::get_single_string(values);

    boost::any n;
    using po::validate;
    validate(n, values, static_cast<T*>(nullptr), 0);
    v = boost::any(fn::optional<T>(boost::any_cast<T>(n)));
}

} // namespace boost
