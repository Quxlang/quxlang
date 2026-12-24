// Copyright 2024-2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/data/compilation_result.hpp>
#include <quxlang/queries/specs/template_instanciation_spec.hpp>

#include <quxlang/manipulators/typeutils.hpp>
#include <quxlang/queries/builtin_template_instanciation.hpp>
#include <quxlang/queries/ensig_initialize.hpp>

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

rpnx::querygraph::coroutine< quxlang::template_instanciation_spec > quxlang::template_instanciation_impl(initialization_reference input)
{
    if (!typeis< temploid_reference >(input.initializee))
    {
        throw quxlang::compiler_bug("template_instanciation called on a non-template selection");
    }

    auto& temploid = as< temploid_reference >(input.initializee);

    auto temploid_kind = co_await rpnx::querygraph::request< symbol_type_query >(temploid);
    if (temploid_kind != symbol_kind::template_)
    {
        throw quxlang::compiler_bug("template_instanciation called on a non-template selection");
    }

    if (co_await rpnx::querygraph::request< template_builtin_query >(temploid))
    {
        co_return co_await rpnx::querygraph::request< builtin_template_instanciation_query >(std::move(input));
    }

    auto const& formal_ensig = co_await rpnx::querygraph::request< temploid_formal_ensig_query >(temploid);
    if (!formal_ensig.has_value())
    {
        throw quxlang::compiler_bug("template_instanciation received an overload reference without a formal ensig");
    }

    type_symbol type_of_this = void_type{};
    if (typeis< submember >(temploid.templexoid))
    {
        type_of_this = as< submember >(temploid.templexoid).of;
    }

    auto params = co_await rpnx::querygraph::request< ensig_initialize_query >(ensig_initialization{
        .ensig = *formal_ensig,
        .params = std::move(input.arguments),
        .adaptations = allowed_adaptations::none,
        .type_of_this = std::move(type_of_this),
        .lookup_kind = input.lookup_kind,
    });
    if (!params.has_value())
    {
        co_return std::nullopt;
    }

    instanciation_reference instance{
        .temploid = std::move(temploid),
        .params = std::move(*params),
    };
    if (formal_ensig->enable_if.has_value())
    {
        bool enabled = co_await rpnx::querygraph::request< constexpr_bool_query >(constexpr_input{
            .expr = *formal_ensig->enable_if,
            .context = instance,
        });
        if (!enabled)
        {
            co_return std::nullopt;
        }
    }
    co_return instance;
}
