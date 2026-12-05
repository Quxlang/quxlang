// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/manipulators/template_selection.hpp>
#include <quxlang/queries/specs/templex_select_template_spec.hpp>

rpnx::querygraph::coroutine< quxlang::templex_select_template_spec > quxlang::templex_select_template_impl(initialization_reference input)
{
    auto initialize_candidate = [&](temploid_reference candidate, temploid_ensig const&, declared_parameters const&)
        -> rpnx::querygraph::coroutine< templex_select_template_spec >::cosubroutine< std::optional< instanciation_reference > >
    {
        initialization_reference candidate_input = input;
        candidate_input.initializee = std::move(candidate);
        co_return co_await rpnx::querygraph::request< template_instanciation_query >(std::move(candidate_input));
    };
    std::optional< instanciation_reference > selected = co_await co_select_template_instance< rpnx::querygraph::coroutine< templex_select_template_spec > >(
        input.initializee, input.arguments.positional.size(), input.arguments.named.size(), initialize_candidate);
    if (!selected.has_value()) co_return std::nullopt;
    co_return selected->temploid;
}
