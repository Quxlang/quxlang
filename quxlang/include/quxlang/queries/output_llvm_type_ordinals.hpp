// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com
#ifndef QUXLANG_QUERIES_OUTPUT_LLVM_TYPE_ORDINALS_HEADER_GUARD
#define QUXLANG_QUERIES_OUTPUT_LLVM_TYPE_ORDINALS_HEADER_GUARD
#include <quxlang/llvm-backend-types.hpp>
namespace quxlang
{
    /** Assigns one shared type-index namespace to all units of an output. */
    struct output_llvm_type_ordinals_query
    {
        static constexpr auto query_id = "output_llvm_type_ordinals";
        using input_type = std::string;
        using output_type = rpnx::cow< std::map< type_symbol, std::uint64_t > >;
    };

    /** All units share the capacity required by the largest runtime descriptor in this output. */
    struct llvm_struct_phase_assignment_capacity
    {
        static constexpr auto subquery_id = "llvm_struct_phase_assignment_capacity";
        using parent_query = output_llvm_type_ordinals_query;
        using input_type = std::monostate;
        using output_type = std::size_t;
    };
} // namespace quxlang
#endif
