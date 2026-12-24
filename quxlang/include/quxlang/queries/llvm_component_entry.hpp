// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_LLVM_COMPONENT_ENTRY_HEADER_GUARD
#define QUXLANG_QUERIES_LLVM_COMPONENT_ENTRY_HEADER_GUARD

#include <quxlang/queries/output_llvm_input.hpp>

namespace quxlang
{
    /** The component entry determines which source routine and runtime assembly start discovery. */
    struct llvm_component_entry
    {
        type_symbol target_name;
        output_kind kind;
        llvm_backend::root_routine_emission root_routine;
        std::optional< std::string > executable_entry_symbol;
        std::optional< type_symbol > post_detect_functanoid;
        std::vector< type_symbol > runtime_asm_roots;

        RPNX_MEMBER_METADATA(llvm_component_entry, target_name, kind, root_routine, executable_entry_symbol, post_detect_functanoid, runtime_asm_roots);
    };

    /** Resolves a component entry without walking its call graph. */
    struct llvm_component_entry_query
    {
        static constexpr auto query_id = "llvm_component_entry";
        using input_type = llvm_component_query_input;
        using output_type = llvm_component_entry;
    };

    /** Resolves runtime feature detectors for an output's configured steppings. */
    struct llvm_attribute_detectors_query
    {
        static constexpr auto query_id = "llvm_attribute_detectors";
        using input_type = std::string;
        using output_type = std::map< std::string, type_symbol >;
    };

    /** Lists the test runner entries shared by all steppings of one output. */
    struct llvm_output_unit_tests_query
    {
        static constexpr auto query_id = "llvm_output_unit_tests";
        using input_type = std::string;
        using output_type = std::vector< llvm_backend::unit_test_entry >;
    };
} // namespace quxlang

#endif // QUXLANG_QUERIES_LLVM_COMPONENT_ENTRY_HEADER_GUARD
