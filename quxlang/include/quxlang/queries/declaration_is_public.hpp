// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_DECLARATION_IS_PUBLIC_HEADER_GUARD
#define QUXLANG_QUERIES_DECLARATION_IS_PUBLIC_HEADER_GUARD

#include <quxlang/data/basic_types.hpp>

namespace quxlang
{
    /** Reports whether a selected declaration permits access from every context. */
    struct declaration_is_public_query
    {
        static constexpr auto query_id = "declaration_is_public";
        using input_type = type_symbol;
        using output_type = bool;
    };
} // namespace quxlang

#endif // QUXLANG_QUERIES_DECLARATION_IS_PUBLIC_HEADER_GUARD
