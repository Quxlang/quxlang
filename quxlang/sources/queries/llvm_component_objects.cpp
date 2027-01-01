// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/ast2/ast2_entity.hpp>
#include <quxlang/exception.hpp>
#include <quxlang/llvm-backend.hpp>
#include <quxlang/manipulators/declaration_alignment.hpp>
#include <quxlang/queries/specs/llvm_component_objects_spec.hpp>

#include <algorithm>

#include "query_helpers.hpp"

rpnx::querygraph::coroutine< quxlang::llvm_component_objects_spec > quxlang::llvm_component_objects_impl(llvm_component_query_input const& input)
{
    auto const& entry = co_await rpnx::querygraph::request< llvm_component_entry_query >(input);
    co_await rpnx::querygraph::request< llvm_component_procedures_query >(input);
    auto const& roots = co_await rpnx::querygraph::subquery_request< llvm_component_object_roots >(input, std::monostate{});

    std::map< type_symbol, llvm_object_info > objects;
    for (auto const& symbol : roots.globals)
    {
        objects.try_emplace(symbol);
    }
    bool const early_init = input.component == llvm_output_component::early_init;
    bool const main_program = input.component == llvm_output_component::main_program;
    if ((early_init && is_executable_output(entry.kind)) || main_program)
    {
        objects.try_emplace(builtin_symbol{.name = "MAIN_FUNCTION_ARRAY"});
    }
    if (input.component == llvm_output_component::post_detect || (early_init && entry.post_detect_functanoid))
    {
        objects.try_emplace(builtin_symbol{.name = "POST_DETECT_FUNCTION_ARRAY"});
    }
    if ((early_init || main_program) && entry.kind == output_kind::unit_test_suite)
    {
        objects.try_emplace(builtin_symbol{.name = "UNIT_TEST_KNOWN_BROKEN"});
        objects.try_emplace(builtin_symbol{.name = "UNIT_TEST_KNOWN_FAILING"});
        objects.try_emplace(builtin_symbol{.name = "UNIT_TEST_COUNT"});
        objects.try_emplace(builtin_symbol{.name = "UNIT_TEST_NAMES"});
        objects.try_emplace(builtin_symbol{.name = "UNIT_TEST_PROC"});
    }

    for (auto const& [symbol, object] : objects)
    {
        if (!llvm_backend::is_main_function_array_symbol(symbol) && !llvm_backend::is_post_detect_function_array_symbol(symbol))
        {
            co_yield rpnx::querygraph::dependency< symbol_type_query >(symbol);
        }
    }
    for (auto const& symbol : roots.antestatal_globals)
    {
        co_yield rpnx::querygraph::dependency< global_is_antestatal_static_query >(symbol);
    }
    for (auto& [symbol, object] : objects)
    {
        if (llvm_backend::is_main_function_array_symbol(symbol))
        {
            object.type = llvm_backend::main_function_array_object_type();
            continue;
        }
        if (llvm_backend::is_post_detect_function_array_symbol(symbol))
        {
            object.type = llvm_backend::post_detect_function_array_object_type();
            continue;
        }
        if (co_await rpnx::querygraph::request< symbol_type_query >(symbol) != symbol_kind::global_variable)
        {
            throw semantic_compilation_error("OBJECT_REF target is not a global object: " + to_string(symbol));
        }
        co_yield rpnx::querygraph::dependency< variable_type_query >(symbol);
        co_yield rpnx::querygraph::dependency< global_init_type_query >(symbol);
        co_yield rpnx::querygraph::dependency< global_is_antestatal_static_query >(symbol);
    }
    for (auto& [symbol, object] : objects)
    {
        if (llvm_backend::is_main_function_array_symbol(symbol) || llvm_backend::is_post_detect_function_array_symbol(symbol))
        {
            continue;
        }
        object.type = co_await rpnx::querygraph::request< variable_type_query >(symbol);
        object.initialization = co_await rpnx::querygraph::request< global_init_type_query >(symbol);
        object.constant = co_await rpnx::querygraph::request< global_is_antestatal_static_query >(symbol);
        if (object.constant)
        {
            co_yield rpnx::querygraph::dependency< antestatal_static_value_query >(symbol);
        }
    }

    // A transitive constant can require storage without an explicit OBJECT_REF or an initializer call.
    for (auto const& symbol : roots.antestatal_globals)
    {
        if (!objects.contains(symbol) && co_await rpnx::querygraph::request< global_is_antestatal_static_query >(symbol))
        {
            co_yield rpnx::querygraph::dependency< antestatal_static_value_query >(symbol);
            auto& object = objects[symbol];
            object.type = co_await rpnx::querygraph::request< variable_type_query >(symbol);
            object.constant = true;
        }
    }
    objects.insert(roots.snapshots.begin(), roots.snapshots.end());
    for (auto const& [symbol, object] : objects)
    {
        co_yield rpnx::querygraph::dependency< class_placement_info_query >(object.type);
    }
    for (auto& [symbol, object] : objects)
    {
        if (object.constant && !typeis< static_snapshot_ref >(symbol))
        {
            co_await rpnx::querygraph::request< antestatal_static_value_query >(symbol);
        }
        auto const& placement = co_await rpnx::querygraph::request< class_placement_info_query >(object.type);
        object.alignment = std::max(object.alignment, placement.alignment);
        if (!typeis< builtin_symbol >(symbol) && !typeis< static_snapshot_ref >(symbol))
        {
            auto const& declaration = co_await rpnx::querygraph::request< symboid_query >(symbol);
            if (typeis< ast2_variable_declaration >(declaration))
            {
                ast2_variable_declaration const& variable = as< ast2_variable_declaration >(declaration);
                object.declaration_location = variable.location;
                std::optional< alignment_declaration > const& request = variable.alignment;
                if (request.has_value())
                {
                    std::uint64_t value = co_await rpnx::querygraph::request< constexpr_u64_query >(constexpr_input{.expr = request->value, .context = symbol});
                    object.alignment = std::max(object.alignment, declaration_alignment_bytes(value, request->is_exponent));
                }
            }
        }
    }
    co_return objects;
}
