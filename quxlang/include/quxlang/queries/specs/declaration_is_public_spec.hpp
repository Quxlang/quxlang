// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_SPECS_DECLARATION_IS_PUBLIC_SPEC_HEADER_GUARD
#define QUXLANG_QUERIES_SPECS_DECLARATION_IS_PUBLIC_SPEC_HEADER_GUARD

#include <quxlang/queries/declaration_is_public.hpp>
#include <quxlang/queries/declaration_privacy.hpp>

#include <rpnx/querygraph/querygraph.hpp>

namespace quxlang
{
    /** Declares the privacy dependency used to classify public declarations. */
    struct declaration_is_public_spec
    {
        using query = declaration_is_public_query;
        using dependencies = rpnx::typelist< declaration_privacy_query >;
    };

    /** Determines whether the selected declaration has no privacy restriction. */
    rpnx::querygraph::coroutine< declaration_is_public_spec > declaration_is_public_impl(type_symbol input);
} // namespace quxlang

#endif // QUXLANG_QUERIES_SPECS_DECLARATION_IS_PUBLIC_SPEC_HEADER_GUARD
