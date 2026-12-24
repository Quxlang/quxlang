// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_LOCAL_SYMBOLS_HEADER_GUARD
#define QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_LOCAL_SYMBOLS_HEADER_GUARD

#include <quxlang/queries/llvm_component_entry.hpp>
#include <quxlang/queries/llvm_component_local_symbols.hpp>
#include <quxlang/queries/llvm_component_objects.hpp>
#include <quxlang/queries/llvm_component_procedures.hpp>
#include <quxlang/queries/llvm_output_component_identities.hpp>

#include <rpnx/querygraph/querygraph.hpp>

namespace quxlang
{
    /** Dependencies for deciding which components access one global. */
    struct llvm_global_is_local_to_component_spec
    {
        using query = llvm_global_is_local_to_component_query;
        using dependencies = rpnx::typelist< llvm_output_component_identities_query, llvm_component_entry_query, llvm_component_objects_query >;
    };

    /** Checks the global against the other phases of the output. */
    rpnx::querygraph::coroutine< llvm_global_is_local_to_component_spec > llvm_global_is_local_to_component_impl(llvm_component_symbol_query_input input);

    /** Dependencies for deciding which components share one procedure address. */
    struct llvm_procedure_is_local_to_component_spec
    {
        using query = llvm_procedure_is_local_to_component_query;
        using dependencies = rpnx::typelist< llvm_output_component_identities_query, llvm_component_entry_query, llvm_component_procedures_query >;
    };

    /** Checks whether the selected stepping requires a shared definition of the procedure. */
    rpnx::querygraph::coroutine< llvm_procedure_is_local_to_component_spec > llvm_procedure_is_local_to_component_impl(llvm_component_symbol_query_input input);
} // namespace quxlang

#endif // QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_LOCAL_SYMBOLS_HEADER_GUARD
