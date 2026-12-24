// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/queries/specs/llvm_component_local_symbols_spec.hpp>

#include <vector>

rpnx::querygraph::coroutine< quxlang::llvm_global_is_local_to_component_spec > quxlang::llvm_global_is_local_to_component_impl(llvm_component_symbol_query_input input)
{
    llvm_component_query_input const& component = input.component;
    type_symbol const& symbol = input.symbol;
    auto const& entry = co_await rpnx::querygraph::request< llvm_component_entry_query >(component);
    if (symbol.type_is< builtin_symbol >() || !is_executable_output(entry.kind))
    {
        co_return false;
    }
    auto const& objects = co_await rpnx::querygraph::request< llvm_component_objects_query >(component);
    if (!objects.contains(symbol))
    {
        co_return false;
    }

    // Each component shares its object definitions across steppings.
    std::vector< llvm_output_query_input > const& identities = co_await rpnx::querygraph::request< llvm_output_component_identities_query >(component.output_name);
    for (llvm_output_query_input const& identity : identities)
    {
        if (identity.stepping_index != 0 || identity.component == component.component)
        {
            continue;
        }
        auto const& other = co_await rpnx::querygraph::request< llvm_component_objects_query >({component.output_name, identity.component});
        if (other.contains(symbol))
        {
            co_return false;
        }
    }
    co_return true;
}

rpnx::querygraph::coroutine< quxlang::llvm_procedure_is_local_to_component_spec > quxlang::llvm_procedure_is_local_to_component_impl(llvm_component_symbol_query_input input)
{
    llvm_component_query_input const& component = input.component;
    type_symbol const& symbol = input.symbol;
    auto const& entry = co_await rpnx::querygraph::request< llvm_component_entry_query >(component);
    auto const& procedures = co_await rpnx::querygraph::request< llvm_component_procedures_query >(component);
    if (!is_executable_output(entry.kind) || !procedures.inlinable_functions.contains(symbol) || procedures.assembly_referenced_procedures.contains(symbol))
    {
        co_return false;
    }
    if (component.component == llvm_output_component::early_init)
    {
        co_return true;
    }

    // Main and post-detection code share procedure addresses within the selected stepping.
    std::vector< llvm_output_query_input > const& identities = co_await rpnx::querygraph::request< llvm_output_component_identities_query >(component.output_name);
    for (llvm_output_query_input const& identity : identities)
    {
        if (identity.stepping_index != 0 || identity.component == component.component || identity.component == llvm_output_component::early_init)
        {
            continue;
        }
        llvm_component_query_input key{component.output_name, identity.component};
        auto const& other_entry = co_await rpnx::querygraph::request< llvm_component_entry_query >(key);
        auto const& other = co_await rpnx::querygraph::request< llvm_component_procedures_query >(key);
        if (symbol == other_entry.target_name || other.inlinable_functions.contains(symbol) ||
            other.asm_functions.contains(symbol) || other.asm_callable_interfaces.contains(symbol))
        {
            co_return false;
        }
    }
    co_return true;
}
