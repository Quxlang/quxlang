// Copyright 2024-2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/data/compilation_result.hpp>
#include <quxlang/manipulators/typeutils.hpp>
#include <quxlang/queries/specs/function_instanciation_spec.hpp>

#include "quxlang/macros.hpp"
#include <quxlang/queries/function_declaration.hpp>


rpnx::querygraph::coroutine< quxlang::function_instanciation_spec > quxlang::function_instanciation_impl(initialization_reference input)
{
    if (!typeis< temploid_reference >(input.initializee))
    {
        throw quxlang::compiler_bug("Internal Compiler Error(this is a compiler bug): Cannot instanciate a non-function with 'function_instanciation' resolver");
    }

    temploid_reference& sel_ref = as< temploid_reference >(input.initializee);
    auto selected_kind = co_await rpnx::querygraph::request< symbol_type_query >(sel_ref);

    if (selected_kind == symbol_kind::template_)
    {
        throw quxlang::compiler_bug("function_instanciation received a template selection. Function templates are not directly callable; set template arguments manually before performing function instanciation.");
    }

    if (selected_kind != symbol_kind::function)
    {
        throw quxlang::compiler_bug("Internal Compiler Error(this is a compiler bug): function_instanciation received a temploid selection that is not a function");
    }


    // Get the overload?
    auto const& formal_ensig = co_await rpnx::querygraph::request< temploid_formal_ensig_query >(sel_ref);
    if (!formal_ensig.has_value())
    {
        throw quxlang::compiler_bug("function_instanciation received an overload reference without a resolvable formal ensig");
    }
    auto const* member = function_member(sel_ref.templexoid);
    auto const& call_set = co_await rpnx::querygraph::request< ensig_initialize_query >(ensig_initialization{
        .ensig = *formal_ensig,
        .params = std::move(input.arguments),
        .adaptations = input.adaptations,
        .type_of_this = member ? member->of : type_symbol(void_type{}),
        .lookup_kind = input.lookup_kind,
    });

    if (!call_set)
    {
        QUX_WHY("No overload set found for function instanciation");
        co_return std::nullopt;
    }

    instatype canonical_params = call_set.value();

    auto const& declaration = co_await rpnx::querygraph::request< function_declaration_query >(sel_ref);
    if (declaration.has_value())
    {
        bool has_explicit_this = false;
        for (auto const& param : declaration->header.call_parameters)
        {
            if (param.api_name == std::optional< std::string >{"THIS"} || param.name == std::optional< std::string >{"THIS"})
            {
                has_explicit_this = true;
                break;
            }
        }

        if (!has_explicit_this)
        {
            auto this_it = canonical_params.named.find("THIS");
            if (this_it != canonical_params.named.end())
            {
                auto& actual = this_it->second;
                type_symbol& type = typeis< parameter_value_instantiation >(actual)
                    ? as< parameter_value_instantiation >(actual).type
                    : as< parameter_type_instantiation >(actual).type;
                if (typeis< ptrref_type >(type))
                {
                    as< ptrref_type >(type).target = thistype{};
                }
                else if (typeis< nvalue_slot >(type))
                {
                    as< nvalue_slot >(type).target = thistype{};
                }
                else if (typeis< dvalue_slot >(type))
                {
                    as< dvalue_slot >(type).target = thistype{};
                }
            }
        }
    }

    instanciation_reference result{.temploid = std::move(sel_ref), .params = std::move(canonical_params)};
    bool deferred_controller = declaration.has_value() && declaration->header.executes_as_coroutine(result.params) &&
        is_template(parameter_instantiation_type(result.params.named.at("CONTROLLER")));
    if (deferred_controller)
    {
        // A nominal controller may contain a partial coroutine descriptor as a template argument.
        type_symbol controller = remove_ref(parameter_instantiation_type(result.params.named.at("CONTROLLER")));
        if (controller.type_is< instanciation_reference >() || controller.type_is< subsymbol >())
        {
            deferred_controller = (co_await rpnx::querygraph::request< symbol_type_query >(controller)) != symbol_kind::class_;
        }
    }
    if (formal_ensig->enable_if.has_value() && !deferred_controller)
    {
        constexpr_input condition{.expr = *formal_ensig->enable_if, .context = result};
        if (!(co_await rpnx::querygraph::request< constexpr_bool_query >(std::move(condition))))
        {
            co_return std::nullopt;
        }
    }
    co_return result;
}
