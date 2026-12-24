// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com
#ifndef QUXLANG_QUERIES_SPECS_OUTPUT_LLVM_TYPE_ORDINALS_HEADER_GUARD
#define QUXLANG_QUERIES_SPECS_OUTPUT_LLVM_TYPE_ORDINALS_HEADER_GUARD
#include <quxlang/queries/antestatal_static_value.hpp>
#include <quxlang/queries/llvm_component_objects.hpp>
#include <quxlang/queries/llvm_component_types.hpp>
#include <quxlang/queries/llvm_output_component_identities.hpp>
#include <quxlang/queries/output_llvm_type_ordinals.hpp>

#include <rpnx/querygraph/querygraph.hpp>
namespace quxlang
{
    /** Collects the materialized types of each component once across all steppings. */
    struct output_llvm_type_ordinals_spec
    {
        using query = output_llvm_type_ordinals_query;
        using dependencies = rpnx::typelist< llvm_component_objects_query, llvm_output_component_identities_query, antestatal_static_value_query, llvm_component_procedures_query, llvm_component_type_roots >;
        using produced_subqueries = rpnx::typelist< llvm_struct_phase_assignment_capacity >;
    };
    /** Assigns deterministic dense type ordinals shared by every compilation unit. */
    rpnx::querygraph::coroutine< output_llvm_type_ordinals_spec > output_llvm_type_ordinals_impl(std::string input);
} // namespace quxlang
#endif
