// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com
#include <quxlang/queries/specs/output_llvm_type_ordinals_spec.hpp>
#include <quxlang/vmir2/routine_requirements.hpp>
rpnx::querygraph::coroutine< quxlang::output_llvm_type_ordinals_spec > quxlang::output_llvm_type_ordinals_impl(std::string input)
{
    std::vector< llvm_output_query_input > const& component_identities = co_await rpnx::querygraph::request< llvm_output_component_identities_query >(std::move(input));
    std::size_t capacity = 1;
    std::set< type_symbol > materialized_types;
    for (llvm_output_query_input const& identity : component_identities)
    {
        if (identity.stepping_index != 0)
        {
            continue;
        }
        llvm_component_query_input key{identity.output_name, identity.component};
        auto const& objects = co_await rpnx::querygraph::request< llvm_component_objects_query >(key);
        auto const& roots = co_await rpnx::querygraph::subquery_request< llvm_component_type_roots >(key, std::monostate{});
        capacity = std::max(capacity, roots.struct_phase_assignment_capacity);
        materialized_types.insert(roots.materialized_types.begin(), roots.materialized_types.end());
        for (auto const& [symbol, object] : objects)
        {
            if (object.constant && !symbol.type_is< static_snapshot_ref >())
            {
                auto const& value = co_await rpnx::querygraph::request< antestatal_static_value_query >(symbol);
                materialized_types.merge(vmir2::directly_materialized_type_indices(value));
            }
        }
    }

    co_yield rpnx::querygraph::subquery_result< llvm_struct_phase_assignment_capacity >(std::monostate{}, capacity);
    co_return rpnx::cow< std::map< type_symbol, std::uint64_t > >(vmir2::assign_type_index_ordinals(std::move(materialized_types)));
}
