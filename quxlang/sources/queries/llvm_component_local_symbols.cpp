// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/queries/specs/llvm_component_local_symbols_spec.hpp>

#include <vector>

rpnx::querygraph::coroutine< quxlang::llvm_global_is_local_to_component_spec > quxlang::llvm_global_is_local_to_component_impl(llvm_component_symbol_query_input input)
{
    llvm_component_query_input const& component = input.component;
    type_symbol const& symbol = input.symbol;
    llvm_component_catalog const& catalog = co_await rpnx::querygraph::request< output_llvm_catalog_query >(component);
    if (symbol.type_is< builtin_symbol >() || !catalog.object_reference_types.contains(symbol) ||
        !catalog.whole_module_output_kind.has_value() || !is_executable_output(*catalog.whole_module_output_kind))
    {
        co_return false;
    }

    // Each phase has a single catalog for all of its steppings.
    std::vector< llvm_output_query_input > const& identities = co_await rpnx::querygraph::request< llvm_output_component_identities_query >(component.output_name);
    for (llvm_output_query_input const& identity : identities)
    {
        if (identity.stepping_index != 0 || identity.component == component.component)
        {
            continue;
        }
        llvm_component_catalog const& other = co_await rpnx::querygraph::request< output_llvm_catalog_query >({component.output_name, identity.component});
        if (other.object_reference_types.contains(symbol))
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
    llvm_component_catalog const& catalog = co_await rpnx::querygraph::request< output_llvm_catalog_query >(component);
    if (!catalog.inlinable_functions.contains(symbol) || catalog.assembly_referenced_procedures.contains(symbol) ||
        !catalog.whole_module_output_kind.has_value() || !is_executable_output(*catalog.whole_module_output_kind))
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
        llvm_component_catalog const& other = co_await rpnx::querygraph::request< output_llvm_catalog_query >({component.output_name, identity.component});
        if (other.procedure_linksymbols.contains(symbol))
        {
            co_return false;
        }
    }
    co_return true;
}
