// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_SPECS_LLVM_UNIT_CHECK_SPEC_HEADER_GUARD
#define QUXLANG_QUERIES_SPECS_LLVM_UNIT_CHECK_SPEC_HEADER_GUARD

#include <quxlang/queries/indexed_source_bundle.hpp>
#include <quxlang/queries/llvm_compiler_builtin_manifest.hpp>
#include <quxlang/queries/llvm_component_entry.hpp>
#include <quxlang/queries/llvm_component_procedures.hpp>
#include <quxlang/queries/llvm_component_types.hpp>
#include <quxlang/queries/llvm_output_component_identities.hpp>
#include <quxlang/queries/llvm_unit_check.hpp>
#include <quxlang/queries/machine_info.hpp>
#include <quxlang/queries/output_build_settings.hpp>
#include <quxlang/queries/output_llvm_backend_options.hpp>
#include <quxlang/queries/output_llvm_type_ordinals.hpp>
#include <quxlang/queries/output_steppings.hpp>

#include <rpnx/querygraph/querygraph.hpp>

namespace quxlang
{
    /** Dependencies for validating a configured LLVM component. */
    struct llvm_unit_check_spec
    {
        using query = llvm_unit_check_query;
        using dependencies = rpnx::typelist< output_build_settings_query, output_llvm_backend_options_query, output_steppings_query, machine_info_query, llvm_component_entry_query, llvm_component_procedures_query, llvm_component_implicit_types_query, llvm_component_imports_query, indexed_source_bundle_query, output_llvm_type_ordinals_query, llvm_output_component_identities_query, llvm_compiler_builtin_manifest_query >;
    };

    /** Checks the component's frontend dependencies before code generation. */
    rpnx::querygraph::coroutine< llvm_unit_check_spec > llvm_unit_check_impl(llvm_output_query_input const& input);
} // namespace quxlang

#endif // QUXLANG_QUERIES_SPECS_LLVM_UNIT_CHECK_SPEC_HEADER_GUARD
