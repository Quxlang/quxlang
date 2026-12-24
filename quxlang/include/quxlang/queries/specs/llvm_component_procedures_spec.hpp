// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_PROCEDURES_SPEC_HEADER_GUARD
#define QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_PROCEDURES_SPEC_HEADER_GUARD

#include <quxlang/queries/asm_procedure_from_symbol.hpp>
#include <quxlang/queries/benchmark_entries.hpp>
#include <quxlang/queries/class_type.hpp>
#include <quxlang/queries/instanciation.hpp>
#include <quxlang/queries/llvm_component_entry.hpp>
#include <quxlang/queries/llvm_component_objects.hpp>
#include <quxlang/queries/llvm_component_procedures.hpp>
#include <quxlang/queries/llvm_component_types.hpp>
#include <quxlang/queries/lookup.hpp>
#include <quxlang/queries/output_binary_information.hpp>
#include <quxlang/queries/struct_runtime_info.hpp>
#include <quxlang/queries/symboid.hpp>
#include <quxlang/queries/symbol_type.hpp>
#include <quxlang/queries/target_configuration.hpp>
#include <quxlang/queries/uintpointer_type.hpp>
#include <quxlang/queries/unit_test_vmir.hpp>
#include <quxlang/queries/vm_procedure3.hpp>
#include <quxlang/queries/vmir_dependencies.hpp>
#include <rpnx/querygraph/querygraph.hpp>

namespace quxlang
{
    struct llvm_procedure_prefetch_spec
    {
        using query = llvm_procedure_prefetch_query;
        using dependencies = rpnx::typelist< symboid_query, direct_dependencies_query, llvm_procedure_prefetch_query >;
    };

    rpnx::querygraph::coroutine< llvm_procedure_prefetch_spec > llvm_procedure_prefetch_impl(type_symbol const& symbol);

    struct llvm_runtime_procedure_spec
    {
        using query = llvm_runtime_procedure_query;
        using dependencies = rpnx::typelist< target_configuration_query, uintpointer_type_query, lookup_query, instanciation_query >;
    };

    rpnx::querygraph::coroutine< llvm_runtime_procedure_spec > llvm_runtime_procedure_impl(llvm_backend::runtime_procedure procedure);

    struct llvm_component_procedures_spec
    {
        using query = llvm_component_procedures_query;
        using dependencies = rpnx::typelist< llvm_component_entry_query, llvm_runtime_procedure_query, vm_procedure3_query, llvm_procedure_prefetch_query, llvm_output_unit_tests_query, output_binary_information_query, benchmark_entries_query, llvm_attribute_detectors_query, direct_dependencies_query, unit_test_vmir_query, asm_procedure_from_symbol_query, symbol_type_query, class_type_query, struct_runtime_info_query, symboid_query >;
        using produced_subqueries = rpnx::typelist< llvm_component_object_roots, llvm_component_type_roots >;
    };

    rpnx::querygraph::coroutine< llvm_component_procedures_spec > llvm_component_procedures_impl(llvm_component_query_input const& input);

    struct llvm_component_imports_spec
    {
        using query = llvm_component_imports_query;
        using dependencies = rpnx::typelist< llvm_component_procedures_query, symboid_query >;
    };

    rpnx::querygraph::coroutine< llvm_component_imports_spec > llvm_component_imports_impl(llvm_component_query_input const& input);
} // namespace quxlang

#endif // QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_PROCEDURES_SPEC_HEADER_GUARD
