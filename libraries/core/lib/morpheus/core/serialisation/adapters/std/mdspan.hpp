#pragma once

// IWYU pragma: always_keep
#include "morpheus/core/base/exceptions.hpp"
#include "morpheus/core/conformance/mdspan.hpp"
#include "morpheus/core/meta/is_specialisation.hpp"
#include "morpheus/core/serialisation/concepts/read_serialiser.hpp"
#include "morpheus/core/serialisation/concepts/write_serialiser.hpp"

#include <array>
#include <cstddef>
#include <type_traits>

namespace morpheus::serialisation::detail
{

template <typename T>
concept IsStdMdspan = meta::IsSpecialisationOf<conf::md::mdspan, T>;

template <std::size_t Dim, concepts::WriteSerialiser Serialiser, typename Mdspan>
void serialiseMdspanDimension(Serialiser& serialiser, Mdspan const& value, std::array<typename Mdspan::index_type, Mdspan::rank()>& indices)
{
    if constexpr (Dim == Mdspan::rank())
    {
        serialiser.serialise(value[indices]);
    }
    else
    {
        auto const extent = value.extent(Dim);
        serialiser.writer().beginSequence(static_cast<std::size_t>(extent));
        for (typename Mdspan::index_type i = 0; i < extent; ++i)
        {
            indices[Dim] = i;
            serialiseMdspanDimension<Dim + 1>(serialiser, value, indices);
        }
        serialiser.writer().endSequence();
    }
}

template <std::size_t Dim, concepts::ReadSerialiser Serialiser, typename Mdspan>
void deserialiseMdspanDimension(Serialiser& serialiser, Mdspan const& value, std::array<typename Mdspan::index_type, Mdspan::rank()>& indices)
{
    if constexpr (Dim == Mdspan::rank())
    {
        using ValueType = typename Mdspan::value_type;
        value[indices] = serialiser.template deserialise<ValueType>();
    }
    else
    {
        auto const extent = value.extent(Dim);
        auto const size = serialiser.reader().beginSequence();
        if (size && *size != static_cast<std::size_t>(extent)) [[unlikely]]
        {
            throwRuntimeException("mdspan extent mismatch at dimension {}: expected {}, got {}.", Dim, extent, *size);
        }

        for (typename Mdspan::index_type i = 0; i < extent; ++i)
        {
            indices[Dim] = i;
            deserialiseMdspanDimension<Dim + 1>(serialiser, value, indices);
        }
        serialiser.reader().endSequence();
    }
}

template <concepts::WriteSerialiser Serialiser, typename ElementType, typename Extents, typename LayoutPolicy, typename AccessorPolicy>
void serialise(Serialiser& serialiser, conf::md::mdspan<ElementType, Extents, LayoutPolicy, AccessorPolicy> const& value)
{
    using Mdspan = conf::md::mdspan<ElementType, Extents, LayoutPolicy, AccessorPolicy>;
    std::array<typename Mdspan::index_type, Mdspan::rank()> indices{};
    serialiseMdspanDimension<0>(serialiser, value, indices);
}

/// Deserialises nested sequences in-place into an existing mutable mdspan view.
/// \note Deserialisation streams directly into the target view without staging and does not provide
///       strong exception safety: if an extent mismatch or read error occurs mid-stream, earlier
///       elements in the target view may already have been modified.
template <concepts::ReadSerialiser Serialiser, typename ElementType, typename Extents, typename LayoutPolicy, typename AccessorPolicy>
requires(!std::is_const_v<ElementType> &&
         std::is_assignable_v<typename conf::md::mdspan<ElementType, Extents, LayoutPolicy, AccessorPolicy>::reference, std::remove_cv_t<ElementType>>)
void deserialise(Serialiser& serialiser, conf::md::mdspan<ElementType, Extents, LayoutPolicy, AccessorPolicy> const& value)
{
    using Mdspan = conf::md::mdspan<ElementType, Extents, LayoutPolicy, AccessorPolicy>;
    std::array<typename Mdspan::index_type, Mdspan::rank()> indices{};
    deserialiseMdspanDimension<0>(serialiser, value, indices);
}

} // namespace morpheus::serialisation::detail
