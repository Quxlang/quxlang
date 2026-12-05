// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_SPECS_TEMPLEX_SELECT_TEMPLATE_SPEC_HEADER_GUARD
#define QUXLANG_QUERIES_SPECS_TEMPLEX_SELECT_TEMPLATE_SPEC_HEADER_GUARD

#include <new>

#include <rpnx/querygraph/querygraph.hpp>

#include <quxlang/queries/specs/symboid_spec.hpp>
#include <quxlang/queries/symbol_type.hpp>
#include <quxlang/queries/templex_builtins.hpp>
#include <quxlang/queries/templex_select_template.hpp>
#include <quxlang/queries/template_instanciation.hpp>
#include <quxlang/queries/temploid_formal_ensig.hpp>

namespace quxlang
{
    struct templex_select_template_spec
    {
        using query = templex_select_template_query;
        using dependencies = rpnx::typelist< symboid_query, symbol_type_query, templex_builtins_query, template_instanciation_query, temploid_formal_ensig_query >;
    };

    rpnx::querygraph::coroutine< templex_select_template_spec > templex_select_template_impl(initialization_reference input);
} // namespace quxlang

#endif // QUXLANG_QUERIES_SPECS_TEMPLEX_SELECT_TEMPLATE_SPEC_HEADER_GUARD
