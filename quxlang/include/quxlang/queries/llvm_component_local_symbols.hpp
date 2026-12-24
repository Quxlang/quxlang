// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_LLVM_COMPONENT_LOCAL_SYMBOLS_HEADER_GUARD
#define QUXLANG_QUERIES_LLVM_COMPONENT_LOCAL_SYMBOLS_HEADER_GUARD

#include <quxlang/queries/output_llvm_catalog.hpp>

namespace quxlang
{
    /** Identifies one symbol in a component across all of its CPU steppings. */
    struct llvm_component_symbol_query_input
    {
        llvm_component_query_input component;
        type_symbol symbol;
        RPNX_MEMBER_METADATA(llvm_component_symbol_query_input, component, symbol);
    };

    /** Reports whether one global has storage unique to the specified executable component. */
    struct llvm_global_is_local_to_component_query
    {
        static constexpr auto query_id = "llvm_global_is_local_to_component";
        using input_type = llvm_component_symbol_query_input;
        using output_type = bool;
    };

    /** Reports whether one procedure can have a distinct address in the specified executable component. */
    struct llvm_procedure_is_local_to_component_query
    {
        static constexpr auto query_id = "llvm_procedure_is_local_to_component";
        using input_type = llvm_component_symbol_query_input;
        using output_type = bool;
    };
} // namespace quxlang

#endif // QUXLANG_QUERIES_LLVM_COMPONENT_LOCAL_SYMBOLS_HEADER_GUARD
