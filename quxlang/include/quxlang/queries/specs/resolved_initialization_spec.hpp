// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_SPECS_RESOLVED_INITIALIZATION_HEADER_GUARD
#define QUXLANG_QUERIES_SPECS_RESOLVED_INITIALIZATION_HEADER_GUARD

#include <quxlang/queries/resolved_initialization.hpp>
#include <quxlang/queries/constexpr_eval_v3.hpp>
#include <quxlang/queries/declaration_is_accessible.hpp>
#include <quxlang/queries/declaration_is_public.hpp>
#include <quxlang/queries/function_declaration.hpp>
#include <quxlang/queries/instanciation.hpp>
#include <quxlang/queries/lookup.hpp>
#include <quxlang/queries/symbol_type.hpp>
#include <quxlang/queries/templex_initialize.hpp>
#include <quxlang/queries/template_instanciation.hpp>
#include <quxlang/queries/temploid_formal_ensig.hpp>
#include <quxlang/queries/templex_builtins.hpp>
#include <quxlang/queries/symboid.hpp>
#include <rpnx/querygraph/querygraph.hpp>

namespace quxlang
{
    /** Declares the queries used to initialize resolved symbols in a lexical scope. */
    struct resolved_initialization_spec
    {
        using query = resolved_initialization_query;
        using dependencies = rpnx::typelist< constexpr_eval_v3_query, declaration_is_accessible_query, declaration_is_public_query, function_declaration_query,
            instanciation_query, lookup_query, symbol_type_query, templex_initialize_query,
            template_instanciation_query, temploid_formal_ensig_query, templex_builtins_query, symboid_query >;
    };

    /** Initializes a resolved symbol, evaluates supplied expressions, and validates declaration access. */
    rpnx::querygraph::coroutine< resolved_initialization_spec > resolved_initialization_impl(resolved_initialization_input request);
}

#endif // QUXLANG_QUERIES_SPECS_RESOLVED_INITIALIZATION_HEADER_GUARD
