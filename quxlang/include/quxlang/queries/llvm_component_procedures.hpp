// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_LLVM_COMPONENT_PROCEDURES_HEADER_GUARD
#define QUXLANG_QUERIES_LLVM_COMPONENT_PROCEDURES_HEADER_GUARD

#include <quxlang/queries/output_llvm_input.hpp>

namespace quxlang
{
    /** Schedules direct callees without waiting for the transitive call graph. */
    struct llvm_procedure_prefetch_query
    {
        static constexpr auto query_id = "llvm_procedure_prefetch";
        using input_type = type_symbol;
        using output_type = std::monostate;
    };

    /** Resolves a runtime operation once for the current target, independently of the calling component. */
    struct llvm_runtime_procedure_query
    {
        static constexpr auto query_id = "llvm_runtime_procedure";
        using input_type = llvm_backend::runtime_procedure;
        using output_type = type_symbol;
    };

    /** Procedure identities needed for partitioning and component-local linkage. */
    struct llvm_component_procedures
    {
        std::set< type_symbol > inlinable_functions;
        std::set< type_symbol > asm_functions;
        std::set< type_symbol > asm_callable_interfaces;
        std::set< type_symbol > assembly_referenced_procedures;
        std::map< llvm_backend::runtime_procedure_reference, type_symbol > runtime_procedures;

        RPNX_MEMBER_METADATA(llvm_component_procedures, inlinable_functions, asm_functions, asm_callable_interfaces, assembly_referenced_procedures, runtime_procedures);
    };

    /** Discovers procedure ownership for one component, independently of lowering. */
    struct llvm_component_procedures_query
    {
        static constexpr auto query_id = "llvm_component_procedures";
        using input_type = llvm_component_query_input;
        using output_type = llvm_component_procedures;
    };

    /** A dynamic import retains its external name independently of its source-level overload. */
    struct llvm_procedure_import
    {
        std::string name;
        std::string library;
        std::optional< std::string > version;
        bool optional = false;

        RPNX_MEMBER_METADATA(llvm_procedure_import, name, library, version, optional);
    };

    /** Lists external procedures required by one component. */
    struct llvm_component_imports_query
    {
        static constexpr auto query_id = "llvm_component_imports";
        using input_type = llvm_component_query_input;
        using output_type = std::map< type_symbol, llvm_procedure_import >;
    };
} // namespace quxlang

#endif // QUXLANG_QUERIES_LLVM_COMPONENT_PROCEDURES_HEADER_GUARD
