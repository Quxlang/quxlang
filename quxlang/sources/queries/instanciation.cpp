// Copyright 2024-2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/data/compilation_result.hpp>
#include <quxlang/queries/specs/instanciation_spec.hpp>




rpnx::querygraph::coroutine< quxlang::instanciation_spec > quxlang::instanciation_impl(initialization_reference input)
{
    symbol_kind kind = co_await rpnx::querygraph::request< symbol_type_query >(input.initializee);
    if (input.initializee.type_is< instanciation_reference >())
    {
        instanciation_reference const& descriptor = input.initializee.get_as< instanciation_reference >();
        std::optional< ast2_function_declaration > declaration = co_await rpnx::querygraph::request< function_declaration_query >(descriptor.temploid);
        if (declaration.has_value() && declaration->header.execution_kind == function_execution_kind::coroutine)
        {
            instatype const& concrete = co_await rpnx::querygraph::request< instanciation_concrete_params_query >(descriptor);
            instatype arguments;
            arguments.positional = concrete.positional;
            for (std::pair< std::string const, parameter_instantiation > const& argument : descriptor.params.named)
            {
                arguments.named.emplace(argument.first, concrete.named.at(argument.first));
            }
            for (std::pair< std::string const, parameter_instantiation > const& argument : input.arguments.named)
            {
                arguments.named[argument.first] = argument.second;
            }
            if (!input.arguments.positional.empty()) arguments.positional = input.arguments.positional;
            input.arguments = std::move(arguments);
            type_symbol initializee = descriptor.temploid;
            input.initializee = std::move(initializee);
            kind = symbol_kind::function;
        }
    }

    std::optional< instanciation_reference > selected;
    if (kind == symbol_kind::functum)
    {
        selected = co_await rpnx::querygraph::request< functum_initialize_query >(input);
    }
    else if (kind == symbol_kind::function)
    {
        selected = co_await rpnx::querygraph::request< function_instanciation_query >(input);
    }
    else if (kind == symbol_kind::template_)
    {
        selected = co_await rpnx::querygraph::request< template_instanciation_query >(std::move(input));
    }
    else if (kind == symbol_kind::templex)
    {
        selected = co_await rpnx::querygraph::request< templex_initialize_query >(std::move(input));
    }
    else
    {
        co_return std::nullopt;
    }

    co_return selected;
}
