// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_LLVM_COMPONENT_TYPES_HEADER_GUARD
#define QUXLANG_QUERIES_LLVM_COMPONENT_TYPES_HEADER_GUARD

#include <quxlang/data/class_type.hpp>
#include <quxlang/queries/llvm_component_procedures.hpp>

namespace quxlang
{
    /** Type identities collected during the same traversal as their referring procedures. */
    struct llvm_type_roots
    {
        std::set< type_symbol > types;
        std::set< type_symbol > runtime_types;
        std::set< type_symbol > materialized_types;
        std::size_t struct_phase_assignment_capacity = 1;

        RPNX_MEMBER_METADATA(llvm_type_roots, types, runtime_types, materialized_types, struct_phase_assignment_capacity);
    };

    struct llvm_component_type_roots
    {
        static constexpr auto subquery_id = "llvm_component_type_roots";
        using parent_query = llvm_component_procedures_query;
        using input_type = std::monostate;
        using output_type = llvm_type_roots;
    };

    /** Describes the declaration needed by any component that reaches this type. */
    struct llvm_type_declaration
    {
        class_kind layout = class_kind::noexist;
        bool interface_slots = false;
        bool trivially_relocatable = false;

        RPNX_MEMBER_METADATA(llvm_type_declaration, layout, interface_slots, trivially_relocatable);
    };

    struct llvm_type_declaration_query
    {
        static constexpr auto query_id = "llvm_type_declaration";
        using input_type = type_symbol;
        using output_type = llvm_type_declaration;
    };

    /** Completes the storage dependency closure without retaining a second copy of the procedure roots. */
    struct llvm_component_implicit_types_query
    {
        static constexpr auto query_id = "llvm_component_implicit_types";
        using input_type = llvm_component_query_input;
        using output_type = std::set< type_symbol >;
    };
} // namespace quxlang

#endif // QUXLANG_QUERIES_LLVM_COMPONENT_TYPES_HEADER_GUARD
