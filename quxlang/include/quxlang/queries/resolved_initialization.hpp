// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_RESOLVED_INITIALIZATION_HEADER_GUARD
#define QUXLANG_QUERIES_RESOLVED_INITIALIZATION_HEADER_GUARD

#include <quxlang/data/basic_types.hpp>
#include <optional>

namespace quxlang
{
    /** Supplies a resolved initializee and the lexical scope of its argument expressions and access checks. */
    struct resolved_initialization_input
    {
        initialization_expression initialization;
        type_symbol context;
        /** Selects specialization or invocation matching after argument expression evaluation. */
        function_lookup_kind lookup_kind = function_lookup_kind::specialization;
        /** Overrides declaration access without changing argument-expression lookup. */
        std::optional< type_symbol > access_context;

        RPNX_MEMBER_METADATA(resolved_initialization_input, initialization, context, lookup_kind, access_context);
    };

    /** Evaluates specialization arguments and checks access to the selected declaration of a resolved symbol. */
    struct resolved_initialization_query
    {
        static constexpr auto query_id = "resolved_initialization";
        using input_type = resolved_initialization_input;
        using output_type = std::optional< type_symbol >;
    };
}

#endif // QUXLANG_QUERIES_RESOLVED_INITIALIZATION_HEADER_GUARD
