// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com
#include <quxlang/queries/specs/llvm_compilation_unit_identities_spec.hpp>
rpnx::querygraph::coroutine< quxlang::llvm_compilation_unit_identities_spec > quxlang::llvm_compilation_unit_identities_impl(std::string input)
{
    auto const& components = co_await rpnx::querygraph::request< llvm_output_component_identities_query >(input);
    auto const& options = co_await rpnx::querygraph::request< output_llvm_backend_options_query >(input);
    if (!build_type_compiles_procedures(*options.build_type))
    {
        co_return components;
    }
    for (auto const& component : components)
    {
        if (component.stepping_index == 0)
        {
            co_yield rpnx::querygraph::dependency< llvm_component_procedures_query >(llvm_component_query_input{input, component.component});
        }
    }
    std::vector< llvm_output_query_input > result;
    for (auto const& component : components)
    {
        llvm_component_query_input key{input, component.component};
        auto const& entry = co_await rpnx::querygraph::request< llvm_component_entry_query >(key);
        auto const& procedures = co_await rpnx::querygraph::request< llvm_component_procedures_query >(key);
        result.push_back(component);
        result.back().unit = llvm_support_data_unit{};
        if (entry.root_routine == llvm_backend::root_routine_emission::definition && !procedures.asm_functions.contains(entry.target_name))
        {
            result.push_back(component);
            result.back().unit = entry.target_name;
        }
        for (type_symbol const& routine : procedures.inlinable_functions)
        {
            result.push_back(component);
            result.back().unit = routine;
        }
    }
    co_return result;
}
