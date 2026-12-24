// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/exception.hpp>
#include <quxlang/manipulators/typeutils.hpp>
#include <quxlang/queries/specs/llvm_compiler_builtin_manifest_spec.hpp>

#include <map>
#include <utility>
#include <vector>

rpnx::querygraph::coroutine< quxlang::llvm_compiler_builtin_manifest_spec > quxlang::llvm_compiler_builtin_manifest_impl(std::string input)
{
    std::vector< llvm_output_query_input > const& component_identities =
        co_await rpnx::querygraph::request< llvm_output_component_identities_query >(input);
    for (auto const& identity : component_identities)
    {
        if (identity.stepping_index == 0)
        {
            co_yield rpnx::querygraph::dependency< llvm_component_objects_query >(llvm_component_query_input{identity.output_name, identity.component});
        }
    }

    std::map< type_symbol, type_symbol > result;
    for (auto const& identity : component_identities)
    {
        if (identity.stepping_index != 0)
        {
            continue;
        }
        auto const& objects = co_await rpnx::querygraph::request< llvm_component_objects_query >({identity.output_name, identity.component});
        for (auto const& [symbol, object] : objects)
        {
            if (!symbol.type_is< builtin_symbol >())
            {
                continue;
            }
            if (co_await rpnx::querygraph::request< global_init_type_query >(symbol) != initialization_type::init_compiler_builtin)
            {
                continue;
            }
            auto [existing, inserted] = result.try_emplace(symbol, object.type);
            if (!inserted && existing->second != object.type)
            {
                throw compiler_bug("Compiler-builtin object has inconsistent LLVM component types: " + to_string(symbol));
            }
        }
    }
    if (result.contains(builtin_symbol{.name = "POST_DETECT_FUNCTION_ARRAY"}))
    {
        auto const& entry = co_await rpnx::querygraph::request< llvm_component_entry_query >({input, llvm_output_component::early_init});
        if (!entry.post_detect_functanoid)
        {
            throw semantic_compilation_error("POST_DETECT_FUNCTION_ARRAY requires a concrete MODULE(RUNTIME)::POST_DETECT functanoid");
        }
    }
    co_return result;
}
