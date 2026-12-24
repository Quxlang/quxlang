// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_SPECS_LLVM_FUNCTION_MODULE_SPEC_HEADER_GUARD
#define QUXLANG_QUERIES_SPECS_LLVM_FUNCTION_MODULE_SPEC_HEADER_GUARD

#include <quxlang/queries/antestatal_static_value.hpp>
#include <quxlang/queries/asm_procedure_from_symbol.hpp>
#include <quxlang/queries/benchmark_entries.hpp>
#include <quxlang/queries/class_placement_info.hpp>
#include <quxlang/queries/enum_info.hpp>
#include <quxlang/queries/flagset_info.hpp>
#include <quxlang/queries/fusion_layout.hpp>
#include <quxlang/queries/indexed_source_bundle.hpp>
#include <quxlang/queries/interface_slot_list.hpp>
#include <quxlang/queries/llvm_compiler_builtin_manifest.hpp>
#include <quxlang/queries/llvm_component_entry.hpp>
#include <quxlang/queries/llvm_component_local_symbols.hpp>
#include <quxlang/queries/llvm_component_objects.hpp>
#include <quxlang/queries/llvm_component_procedures.hpp>
#include <quxlang/queries/llvm_component_types.hpp>
#include <quxlang/queries/llvm_function_module.hpp>
#include <quxlang/queries/llvm_output_component_identities.hpp>
#include <quxlang/queries/machine_info.hpp>
#include <quxlang/queries/output_binary_information.hpp>
#include <quxlang/queries/output_build_settings.hpp>
#include <quxlang/queries/output_llvm_backend_options.hpp>
#include <quxlang/queries/output_llvm_type_ordinals.hpp>
#include <quxlang/queries/output_steppings.hpp>
#include <quxlang/queries/procedure_linksymbol.hpp>
#include <quxlang/queries/struct_layout.hpp>
#include <quxlang/queries/struct_runtime_info.hpp>
#include <quxlang/queries/union_info.hpp>
#include <quxlang/queries/unit_test_vmir.hpp>
#include <quxlang/queries/variant_info.hpp>
#include <quxlang/queries/vm_procedure3.hpp>
#include <quxlang/queries/vmir_dependencies.hpp>

#include <rpnx/querygraph/querygraph.hpp>

namespace quxlang
{
    /** Dependencies for lowering one independently cached procedure module. */
    struct llvm_function_module_spec
    {
        using query = llvm_function_module_query;
        using dependencies = rpnx::typelist< output_build_settings_query, llvm_component_entry_query, llvm_component_procedures_query, llvm_component_type_roots, llvm_component_implicit_types_query, llvm_type_declaration_query, llvm_component_objects_query, llvm_component_imports_query, llvm_attribute_detectors_query, llvm_output_unit_tests_query, output_binary_information_query, benchmark_entries_query, procedure_linksymbol_query, direct_dependencies_query, output_llvm_backend_options_query, output_steppings_query, machine_info_query, unit_test_vmir_query, vm_procedure3_query, asm_procedure_from_symbol_query, antestatal_static_value_query, class_placement_info_query, indexed_source_bundle_query, interface_slot_list_query, enum_info_query, flagset_info_query, struct_layout_query, struct_runtime_info_query, union_info_query, variant_info_query, fusion_layout_query, output_llvm_type_ordinals_query, llvm_output_component_identities_query, llvm_compiler_builtin_manifest_query, llvm_global_is_local_to_component_query, llvm_procedure_is_local_to_component_query, llvm_struct_phase_assignment_capacity >;
    };

    /** Lowers a procedure once for its output, component, and stepping, including build-policy preoptimization. */
    rpnx::querygraph::coroutine< llvm_function_module_spec > llvm_function_module_impl(llvm_output_query_input const& input);
} // namespace quxlang

#endif // QUXLANG_QUERIES_SPECS_LLVM_FUNCTION_MODULE_SPEC_HEADER_GUARD
