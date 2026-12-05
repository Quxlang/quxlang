// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/queries/specs/declaration_is_public_spec.hpp>

#include <utility>

rpnx::querygraph::coroutine< quxlang::declaration_is_public_spec > quxlang::declaration_is_public_impl(type_symbol input)
{
    std::optional< resolved_privacy_scope > const& privacy = co_await rpnx::querygraph::request< declaration_privacy_query >(std::move(input));
    co_return !privacy.has_value();
}
