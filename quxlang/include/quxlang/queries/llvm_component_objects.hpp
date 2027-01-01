// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_LLVM_COMPONENT_OBJECTS_HEADER_GUARD
#define QUXLANG_QUERIES_LLVM_COMPONENT_OBJECTS_HEADER_GUARD

#include <quxlang/queries/llvm_component_procedures.hpp>

namespace quxlang
{
    /** Describes an object without retaining its initializer or its VMIR. */
    struct llvm_object_info
    {
        type_symbol type;
        std::uint64_t alignment = 0;
        std::optional< initialization_type > initialization;
        bool constant = false;
        std::optional< source_location > declaration_location;

        RPNX_MEMBER_METADATA(llvm_object_info, type, alignment, initialization, constant, declaration_location);
    };

    /** The procedure walk publishes object roots once, including local snapshots with no global declaration. */
    struct llvm_object_roots
    {
        std::set< type_symbol > globals;
        std::set< type_symbol > antestatal_globals;
        std::map< type_symbol, llvm_object_info > snapshots;

        RPNX_MEMBER_METADATA(llvm_object_roots, globals, antestatal_globals, snapshots);
    };

    struct llvm_component_object_roots
    {
        static constexpr auto subquery_id = "llvm_component_object_roots";
        using parent_query = llvm_component_procedures_query;
        using input_type = std::monostate;
        using output_type = llvm_object_roots;
    };

    /** Resolves the types, alignments and initialization rules of reachable objects. */
    struct llvm_component_objects_query
    {
        static constexpr auto query_id = "llvm_component_objects";
        using input_type = llvm_component_query_input;
        using output_type = std::map< type_symbol, llvm_object_info >;
    };
} // namespace quxlang

#endif // QUXLANG_QUERIES_LLVM_COMPONENT_OBJECTS_HEADER_GUARD
