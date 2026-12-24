// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/keywords.hpp>
#include <quxlang/llvm_type_dependencies.hpp>
#include <quxlang/manipulators/typeutils.hpp>
#include <quxlang/queries/specs/llvm_component_types_spec.hpp>

#include <algorithm>
#include <utility>
#include <vector>

#include "query_helpers.hpp"

rpnx::querygraph::coroutine< quxlang::llvm_type_declaration_spec > quxlang::llvm_type_declaration_impl(type_symbol const& type)
{
    llvm_type_declaration result;
    auto const kind = co_await rpnx::querygraph::request< symbol_type_query >(type);
    if (kind == symbol_kind::interface_)
    {
        result.interface_slots = true;
        co_yield rpnx::querygraph::dependency< interface_slot_list_query >(type);
    }
    else if (kind == symbol_kind::class_)
    {
        result.layout = co_await rpnx::querygraph::request< class_type_query >(type);
        switch (result.layout)
        {
        case class_kind::enum_:
            co_await rpnx::querygraph::request< enum_info_query >(type);
            break;
        case class_kind::flagset:
            co_await rpnx::querygraph::request< flagset_info_query >(type);
            break;
        case class_kind::generic:
        case class_kind::generic_ref:
        case class_kind::struct_:
        {
            result.layout = class_kind::struct_;
            co_yield rpnx::querygraph::dependency< struct_layout_query >(type);
            auto const& tags = co_await rpnx::querygraph::request< struct_tags_query >(type);
            result.trivially_relocatable = tags.contains(keywords::trivially_relocatable);
            break;
        }
        case class_kind::union_:
            co_yield rpnx::querygraph::dependency< union_info_query >(type);
            co_await rpnx::querygraph::request< fusion_layout_query >(type);
            break;
        case class_kind::variant:
            co_yield rpnx::querygraph::dependency< variant_info_query >(type);
            co_await rpnx::querygraph::request< fusion_layout_query >(type);
            break;
        default:
            break;
        }
    }
    co_return result;
}

rpnx::querygraph::coroutine< quxlang::llvm_component_implicit_types_spec > quxlang::llvm_component_implicit_types_impl(llvm_component_query_input const& input)
{
    co_await rpnx::querygraph::request< llvm_component_procedures_query >(input);
    auto const& roots = co_await rpnx::querygraph::subquery_request< llvm_component_type_roots >(input, std::monostate{});
    auto const& objects = co_await rpnx::querygraph::request< llvm_component_objects_query >(input);

    // The immutable roots and the disjoint set of additional types keep worklist entries stable.
    std::set< type_symbol > result;
    std::vector< type_symbol const* > pending;
    pending.reserve(roots.types.size());
    for (auto const& type : roots.types)
    {
        pending.push_back(&type);
    }
    auto enqueue_type = [&](type_symbol const& type)
    {
        if (roots.types.contains(type))
        {
            return;
        }
        auto [position, inserted] = result.insert(type);
        if (inserted)
        {
            pending.push_back(&*position);
        }
    };
    for (auto const& [symbol, object] : objects)
    {
        enqueue_type(object.type);
    }

    while (!pending.empty())
    {
        auto round = std::exchange(pending, {});
        std::vector< type_symbol const* > placements;
        std::vector< type_symbol const* > declarations;
        for (auto position = round.rbegin(); position != round.rend(); ++position)
        {
            auto const& type = **position;
            bool const placement = llvm_backend::visit_storage_type_dependencies(type, enqueue_type);
            if (placement && !type.type_is< size_type >() && !type.type_is< address_type >())
            {
                placements.push_back(&type);
                co_yield rpnx::querygraph::dependency< class_placement_info_query >(type);
            }
            if (llvm_backend::requires_type_declaration(type))
            {
                declarations.push_back(&type);
                co_yield rpnx::querygraph::dependency< llvm_type_declaration_query >(type);
            }
        }
        for (auto const* type : placements)
        {
            co_await rpnx::querygraph::request< class_placement_info_query >(*type);
        }
        for (auto const* declaration : declarations)
        {
            auto const& type = *declaration;
            auto const& requirements = co_await rpnx::querygraph::request< llvm_type_declaration_query >(type);
            if (requirements.interface_slots)
            {
                auto const& slots = co_await rpnx::querygraph::request< interface_slot_list_query >(type);
                for (auto const& slot : slots)
                {
                    for (auto const& positional : slot.key.concrete_params.positional)
                    {
                        enqueue_type(positional);
                    }
                    for (auto const& [name, named] : slot.key.concrete_params.named)
                    {
                        enqueue_type(named);
                    }
                    if (slot.key.concrete_return_type)
                    {
                        enqueue_type(*slot.key.concrete_return_type);
                    }
                }
            }
            switch (requirements.layout)
            {
            case class_kind::struct_:
            {
                auto const& layout = co_await rpnx::querygraph::request< struct_layout_query >(type);
                for (auto const& field : layout.fields)
                {
                    enqueue_type(field.type);
                }
                break;
            }
            case class_kind::union_:
            {
                auto const& info = co_await rpnx::querygraph::request< union_info_query >(type);
                for (auto const& option : info.options)
                {
                    enqueue_type(option.type);
                }
                break;
            }
            case class_kind::variant:
            {
                auto const& info = co_await rpnx::querygraph::request< variant_info_query >(type);
                for (auto const& alternative : info.alternatives)
                {
                    enqueue_type(alternative);
                }
                break;
            }
            default:
                break;
            }
        }
    }
    co_return result;
}
