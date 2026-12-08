// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/queries/specs/resolved_initialization_spec.hpp>
#include <quxlang/data/compilation_result.hpp>
#include <quxlang/data/constexpr_types.hpp>
#include <quxlang/manipulators/typeutils.hpp>
#include <quxlang/manipulators/template_selection.hpp>

rpnx::querygraph::coroutine< quxlang::resolved_initialization_spec > quxlang::resolved_initialization_impl(resolved_initialization_input request)
{
    initialization_expression expression = std::move(request.initialization);
    initialization_reference output{.initializee = expression.initializee, .lookup_kind = request.lookup_kind};
    symbol_kind initializee_kind = co_await rpnx::querygraph::request< symbol_type_query >(output.initializee);
    if (output.initializee.type_is< instanciation_reference >())
    {
        instanciation_reference const& descriptor = output.initializee.get_as< instanciation_reference >();
        std::optional< ast2_function_declaration > declaration = co_await rpnx::querygraph::request< function_declaration_query >(descriptor.temploid);
        if (declaration.has_value() && declaration->header.controller_parameter.has_value())
        {
            initializee_kind = symbol_kind::function;
        }
    }
    std::optional< instanciation_reference > selected;
    if (initializee_kind == symbol_kind::functum || initializee_kind == symbol_kind::function)
    {
        for (expression_arg const& argument : expression.arguments)
        {
            constexpr_input_v3 evaluation;
            evaluation.expr = argument.value;
            evaluation.context = request.context;
            constexpr_result_v3 result = co_await rpnx::querygraph::request< constexpr_eval_v3_query >(std::move(evaluation));
            if (!result.type_binding_result.has_value())
            {
                throw semantic_compilation_error("Function specialization arguments must name types");
            }
            if (argument.unpack)
            {
                type_symbol const schema = remove_ref(*result.type_binding_result);
                if (!schema.type_is< composite_type >())
                    throw semantic_compilation_error("Function specialization unpack requires a composite type");
                for (std::pair< std::string const, type_symbol > const& field : schema.get_as< composite_type >().fields)
                {
                    parameter_instantiation parameter = make_type_instantiation(field.second);
                    if (is_positional_composite_member(field.first)) output.arguments.positional.push_back(std::move(parameter));
                    else if (!output.arguments.named.emplace(field.first, std::move(parameter)).second)
                        throw semantic_compilation_error("Duplicate specialization argument @" + field.first);
                }
                continue;
            }
            parameter_instantiation parameter = make_type_instantiation(*result.type_binding_result);
            if (argument.name.has_value())
            {
                if (!output.arguments.named.emplace(*argument.name, std::move(parameter)).second)
                    throw semantic_compilation_error("Duplicate specialization argument @" + *argument.name);
            }
            else output.arguments.positional.push_back(std::move(parameter));
        }
        selected = co_await rpnx::querygraph::request< instanciation_query >(std::move(output));
    }
    else if (initializee_kind == symbol_kind::templex || initializee_kind == symbol_kind::template_)
    {
        for (expression_arg const& argument : expression.arguments)
        {
            if (argument.unpack) throw semantic_compilation_error("Specialization unpack requires a function binding");
        }
        if (expression.arguments.empty())
        {
            selected = co_await rpnx::querygraph::request< templex_initialize_query >(std::move(output));
        }
        else
        {
            std::vector< expression_arg const* > positional_arguments;
            std::map< std::string, expression_arg const* > named_arguments;
            for (expression_arg const& argument : expression.arguments)
            {
                if (argument.name.has_value()) named_arguments[*argument.name] = &argument;
                else positional_arguments.push_back(&argument);
            }
            auto parameter_name = [](declared_parameter const& parameter, std::string const& api_name) -> std::string
            {
                if (parameter.name.has_value()) return *parameter.name;
                if (parameter.api_name.has_value()) return *parameter.api_name;
                type_symbol const& type = parameter.type;
                if (typeis< auto_temploidic >(type) && !as< auto_temploidic >(type).name.empty()) return as< auto_temploidic >(type).name;
                if (typeis< decay_temploidic >(type) && !as< decay_temploidic >(type).name.empty()) return as< decay_temploidic >(type).name;
                if (typeis< type_temploidic >(type) && !as< type_temploidic >(type).name.empty()) return as< type_temploidic >(type).name;
                return api_name;
            };
            auto evaluate_argument = [&](argif const& formal, expression_arg const& argument)
                -> rpnx::querygraph::coroutine< resolved_initialization_spec >::cosubroutine< std::optional< parameter_instantiation > >
            {
                constexpr_input_v3 evaluation;
                evaluation.expr = argument.value;
                evaluation.context = request.context;
                if (formal.template_parameter == template_parameter_kind::value)
                {
                    evaluation.expected_result_type = formal.type;
                    constexpr_result_v3 result = co_await rpnx::querygraph::request< constexpr_eval_v3_query >(std::move(evaluation));
                    auto value = result.values.find(constexpr_primary_result_id);
                    if (value == result.values.end()) co_return std::nullopt;
                    co_return parameter_value_instantiation{.type = formal.type, .value = value->second};
                }
                constexpr_result_v3 result = co_await rpnx::querygraph::request< constexpr_eval_v3_query >(std::move(evaluation));
                if (!result.type_binding_result.has_value()) co_return std::nullopt;
                assert(is_canonical(*result.type_binding_result));
                co_return parameter_type_instantiation{.type = *result.type_binding_result};
            };
            auto initialize_candidate = [&](temploid_reference candidate, temploid_ensig const& formal, declared_parameters const& declaration)
                -> rpnx::querygraph::coroutine< resolved_initialization_spec >::cosubroutine< std::optional< instanciation_reference > >
            {
                initialization_reference initialization;
                initialization.initializee = std::move(candidate);
                initialization.lookup_kind = output.lookup_kind;
                for (std::size_t index = 0; index < formal.interface.positional.size(); ++index)
                {
                    std::optional< parameter_instantiation > argument = co_await evaluate_argument(formal.interface.positional.at(index), *positional_arguments.at(index));
                    if (!argument.has_value()) co_return std::nullopt;
                    initialization.arguments.positional.push_back(std::move(*argument));
                }
                for (std::pair< std::string const, declared_parameter > const& parameter : declaration.named)
                {
                    std::string name = parameter_name(parameter.second, parameter.first);
                    auto argument = named_arguments.find(parameter.first);
                    if (argument == named_arguments.end()) argument = named_arguments.find(name);
                    if (argument == named_arguments.end()) co_return std::nullopt;
                    std::optional< parameter_instantiation > evaluated = co_await evaluate_argument(formal.interface.named.at(name), *argument->second);
                    if (!evaluated.has_value()) co_return std::nullopt;
                    initialization.arguments.named[name] = std::move(*evaluated);
                }
                co_return co_await rpnx::querygraph::request< template_instanciation_query >(std::move(initialization));
            };
            selected = co_await co_select_template_instance< rpnx::querygraph::coroutine< resolved_initialization_spec > >(
                output.initializee, positional_arguments.size(), named_arguments.size(), initialize_candidate);
        }
    }
    else
    {
        if (!expression.arguments.empty())
            throw semantic_compilation_error("Initialization arguments require a function or template");
        assert(!type_is_contextual(output));
        co_return output;
    }

    if (!selected.has_value()) co_return std::nullopt;
    bool const is_public = co_await rpnx::querygraph::request< declaration_is_public_query >(*selected);
    bool accessible = is_public ||
        (co_await rpnx::querygraph::request< declaration_is_accessible_query >(declaration_access_request{
            .accessor_context = request.access_context.value_or(request.context),
            .selected_declaration = *selected,
        }));
    if (!accessible)
    {
        throw semantic_compilation_error("Selected overload " + to_string(*selected) + " is private in context " + to_string(request.access_context.value_or(request.context)));
    }
    if (initializee_kind == symbol_kind::templex || initializee_kind == symbol_kind::template_)
    {
        co_return co_await rpnx::querygraph::request< lookup_query >(contextual_type_reference{.context = request.context, .type = *selected});
    }
    if (!is_public && request.access_context.has_value())
        co_return attached_type_reference{.carrying_type = void_type{}, .attached_symbol = *selected, .access_context = std::move(request.access_context)};
    co_return *selected;
}
