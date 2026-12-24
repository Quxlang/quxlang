// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_TYPES_SPEC_HEADER_GUARD
#define QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_TYPES_SPEC_HEADER_GUARD

#include <quxlang/queries/class_placement_info.hpp>
#include <quxlang/queries/class_type.hpp>
#include <quxlang/queries/enum_info.hpp>
#include <quxlang/queries/flagset_info.hpp>
#include <quxlang/queries/fusion_layout.hpp>
#include <quxlang/queries/interface_slot_list.hpp>
#include <quxlang/queries/llvm_component_objects.hpp>
#include <quxlang/queries/llvm_component_types.hpp>
#include <quxlang/queries/struct_layout.hpp>
#include <quxlang/queries/struct_tags.hpp>
#include <quxlang/queries/symbol_type.hpp>
#include <quxlang/queries/union_info.hpp>
#include <quxlang/queries/variant_info.hpp>
#include <rpnx/querygraph/querygraph.hpp>

namespace quxlang
{
    struct llvm_type_declaration_spec
    {
        using query = llvm_type_declaration_query;
        using dependencies = rpnx::typelist< symbol_type_query, class_type_query, enum_info_query, flagset_info_query, struct_tags_query, fusion_layout_query, struct_layout_query, interface_slot_list_query, union_info_query, variant_info_query >;
    };

    rpnx::querygraph::coroutine< llvm_type_declaration_spec > llvm_type_declaration_impl(type_symbol const& type);

    struct llvm_component_implicit_types_spec
    {
        using query = llvm_component_implicit_types_query;
        using dependencies = rpnx::typelist< llvm_component_procedures_query, llvm_component_type_roots, llvm_component_objects_query, class_placement_info_query, llvm_type_declaration_query, interface_slot_list_query, struct_layout_query, union_info_query, variant_info_query >;
    };

    rpnx::querygraph::coroutine< llvm_component_implicit_types_spec > llvm_component_implicit_types_impl(llvm_component_query_input const& input);
} // namespace quxlang

#endif // QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_TYPES_SPEC_HEADER_GUARD
