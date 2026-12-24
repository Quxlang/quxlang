// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_VM_PROCEDURE3_HEADER_GUARD
#define QUXLANG_QUERIES_VM_PROCEDURE3_HEADER_GUARD

#include <quxlang/cow.hpp>
#include <quxlang/data/basic_types.hpp>
#include <quxlang/vmir2/vmir2.hpp>

namespace quxlang
{
    struct vm_procedure3_query
    {
        static constexpr auto query_id = "vm_procedure3";
        // A body lookup reuses its procedure key across every enclosing publication.
        using input_type = cow< instanciation_reference >;
        using output_type = vmir2::functanoid_routine3;
    };
} // namespace quxlang

#endif // QUXLANG_QUERIES_VM_PROCEDURE3_HEADER_GUARD
