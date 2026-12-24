// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_OBJECTS_SPEC_HEADER_GUARD
#define QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_OBJECTS_SPEC_HEADER_GUARD

#include <quxlang/queries/antestatal_static_value.hpp>
#include <quxlang/queries/class_placement_info.hpp>
#include <quxlang/queries/constexpr_u64.hpp>
#include <quxlang/queries/global_init_type.hpp>
#include <quxlang/queries/global_is_antestatal_static.hpp>
#include <quxlang/queries/llvm_component_entry.hpp>
#include <quxlang/queries/llvm_component_objects.hpp>
#include <quxlang/queries/symboid.hpp>
#include <quxlang/queries/symbol_type.hpp>
#include <quxlang/queries/variable_type.hpp>
#include <rpnx/querygraph/querygraph.hpp>

namespace quxlang
{
    struct llvm_component_objects_spec
    {
        using query = llvm_component_objects_query;
        using dependencies = rpnx::typelist< llvm_component_entry_query, llvm_component_procedures_query, llvm_component_object_roots, symbol_type_query, global_is_antestatal_static_query, variable_type_query, global_init_type_query, antestatal_static_value_query, class_placement_info_query, symboid_query, constexpr_u64_query >;
    };

    rpnx::querygraph::coroutine< llvm_component_objects_spec > llvm_component_objects_impl(llvm_component_query_input const& input);
} // namespace quxlang

#endif // QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_OBJECTS_SPEC_HEADER_GUARD
