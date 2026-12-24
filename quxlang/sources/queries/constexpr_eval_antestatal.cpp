// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/data/compilation_result.hpp>
#include <quxlang/data/machine.hpp>
#include <quxlang/manipulators/body_context.hpp>
#include <quxlang/queries/specs/constexpr_eval_antestatal_spec.hpp>
#include <quxlang/queries/specs/constexpr_eval_v3_spec.hpp>

#include "quxlang/bytemath.hpp"
#include "quxlang/macros.hpp"
#include "quxlang/vmir2/ir2_constexpr_interpreter.hpp"
#include "quxlang/vmir2/source_index.hpp"

#include <algorithm>
#include <exception>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "query_helpers.hpp"

namespace quxlang::detail
{
    /** Resolves type dependencies and encoded values for constant materialization. */
    struct constexpr_antestatal_materialization
    {
        /// Returns true when the type symbol represents the compiler's readonly STRING_CONSTANT type.
        static auto is_string_constant_type(type_symbol const& type) -> bool
        {
            return typeis< readonly_constant >(type) && as< readonly_constant >(type).kind == constant_kind::string;
        }

        /// Decodes a STRINGLIKE serialization payload as UINTANY length followed by exactly that many string bytes.
        static auto decode_uintany_string(std::vector< std::byte > const& encoded) -> constexpr_string
        {
        std::uint64_t length = 0;
        std::uint64_t shift = 0;
        std::size_t pos = 0;
        while (pos < encoded.size())
        {
            auto byte_value = static_cast< std::uint64_t >(std::to_integer< std::uint8_t >(encoded.at(pos)));
            pos++;

            if (shift >= 64 || ((byte_value & 127U) << shift) >> shift != (byte_value & 127U))
            {
                throw quxlang::semantic_compilation_error("STRINGLIKE UINTANY length is too large");
            }
            length += (byte_value & 127U) << shift;

            if ((byte_value & 128U) == 0)
            {
                if (encoded.size() - pos != length)
                {
                    throw quxlang::semantic_compilation_error("STRINGLIKE serialized string length does not match byte count");
                }

                quxlang::constexpr_string result;
                result.bytes.insert(result.bytes.end(), encoded.begin() + static_cast< std::ptrdiff_t >(pos), encoded.end());
                return result;
            }

            shift += 7;
            if (shift >= 64)
            {
                throw quxlang::semantic_compilation_error("STRINGLIKE UINTANY length is too large");
            }
            length += std::uint64_t{1} << shift;
        }

        throw quxlang::semantic_compilation_error("STRINGLIKE serialized string is missing its UINTANY length terminator");
        }

        /// Converts legacy constexpr input into the versioned constexpr v3 input shape.
        static auto make_v3_input(constexpr_input2 input) -> constexpr_input_v3
        {
        constexpr_input_v3 result;
        result.expr = std::move(input.expr);
        result.context = std::move(input.context);
        result.expected_result_type = input.require_antestatal_result ? std::optional< quxlang::type_symbol >(std::move(input.type)) : std::nullopt;
        result.antestatal_global_symbol = std::move(input.antestatal_global_symbol);
        result.mutable_statics = input.emit_static_results;
        return result;
        }

        /// Adds nested value types that may require struct layout during antestatal materialization.
        static auto add_type_for_layout_scan(std::vector< type_symbol >& pending, type_symbol const& type) -> void
        {
        if (type.type_is< quxlang::nvalue_slot >())
        {
            pending.push_back(type.get_as< quxlang::nvalue_slot >().target);
            return;
        }
        if (type.type_is< quxlang::dvalue_slot >())
        {
            pending.push_back(type.get_as< quxlang::dvalue_slot >().target);
            return;
        }
        if (type.type_is< quxlang::ptrref_type >())
        {
            pending.push_back(type.get_as< quxlang::ptrref_type >().target);
            return;
        }
        if (type.type_is< quxlang::attached_type_reference >())
        {
            pending.push_back(type.get_as< quxlang::attached_type_reference >().carrying_type);
            return;
        }
        if (type.type_is< quxlang::readonly_constant >())
        {
            pending.push_back(ptrref_type{.target = int_type{.bits = 8, .has_sign = false}, .ptr_class = pointer_class::array, .qual = qualifier::constant});
            return;
        }
        if (type.type_is< quxlang::array_type >())
        {
            pending.push_back(type.get_as< quxlang::array_type >().element_type);
            return;
        }
        if (type.type_is< quxlang::storage >())
        {
            for (auto const& storable_type : type.get_as< quxlang::storage >().storable_types)
            {
                pending.push_back(storable_type);
            }
            return;
        }
        }

        /// Returns true when a type symbol may need semantic aggregate information before interpretation.
        static auto type_might_have_layout(type_symbol const& type) -> bool
        {
            return type.type_is< composite_type >() || type.type_is< subsymbol >() || type.type_is< submember >() || type.type_is< subtag_type >() || type.type_is< instanciation_reference >() || type.type_is< readonly_constant >() ||
                (type.type_is< builtin_symbol >() && (is_builtin_enum_name(type.get_as< builtin_symbol >().name) || is_builtin_struct_name(type.get_as< builtin_symbol >().name)));
        }
    };
} // namespace quxlang::detail

/// Evaluates a constexpr v3 expression and returns every requested result ID.
rpnx::querygraph::coroutine< quxlang::constexpr_eval_v3_spec > quxlang::constexpr_eval_v3_impl(constexpr_input_v3 const& input)
{
    vmir2::ir2_constexpr_interpreter interp;
    [[maybe_unused]] std::vector< std::string > debug_lines;
    if constexpr (QUXLANG_DEBUG_MESSAGES_ENABLED)
    {
        interp.set_debug_line_handler([&debug_lines](std::string line)
                                      {
                                          debug_lines.push_back(std::move(line));
                                      });
    }
    rpnx::cow< vmir2::source_index > const& indexed_source_bundle = co_await rpnx::querygraph::request< indexed_source_bundle_query >(std::monostate{});
    interp.set_source_index(indexed_source_bundle);
    machine_target_info const& machine_info = co_await rpnx::querygraph::request< machine_info_query >(std::monostate{});
    bool layoutless_target = cpu_is_layoutless(machine_info.cpu_type);
    if (!layoutless_target)
    {
        interp.require_physical_layout();
    }

    interp.set_constexpr_result_global_symbol(input.antestatal_global_symbol);

    std::set< type_symbol > layout_types;
    std::set< type_symbol > loaded_types;
    // Each set owns the discovered symbols until evaluation finishes, including those in earlier rounds.
    std::set< type_symbol > queued_functanoids;
    std::vector< type_symbol const* > pending_functanoids;
    std::set< type_symbol > queued_antestatal_globals;
    std::vector< type_symbol const* > pending_antestatal_globals;

    auto enqueue_functanoid = [&](type_symbol const& funcname)
    {
        if (!typeis< instanciation_reference >(funcname))
        {
            throw compiler_bug("functanoid dependency is not an instanciation reference: " + to_string(funcname));
        }
        auto [position, inserted] = queued_functanoids.insert(funcname);
        if (inserted)
        {
            pending_functanoids.push_back(&*position);
        }
    };

    auto enqueue_antestatal_global = [&](type_symbol const& symbol)
    {
        if (input.antestatal_global_symbol.has_value() && *input.antestatal_global_symbol == symbol)
        {
            return;
        }
        auto [position, inserted] = queued_antestatal_globals.insert(symbol);
        if (inserted)
        {
            pending_antestatal_globals.push_back(&*position);
        }
    };

    auto enqueue_antestatal_globals = [&](std::set< type_symbol > const& symbols)
    {
        for (type_symbol const& symbol : symbols)
        {
            enqueue_antestatal_global(symbol);
        }
    };

    auto enqueue_layouts = [&](std::set< type_symbol > const& types)
    {
        for (type_symbol const& type : types)
        {
            layout_types.insert(type);
        }
    };

    /// Adds all queued struct layouts needed to materialize or execute constexpr values.
    auto add_queued_layouts = [&]() -> rpnx::querygraph::coroutine< quxlang::constexpr_eval_v3_spec >::cosubroutine< void >
    {
        std::vector< type_symbol > pending;
        while (!layout_types.empty())
        {
            pending.push_back(std::move(layout_types.extract(layout_types.begin()).value()));
            while (!pending.empty())
            {
                auto [position, inserted] = loaded_types.insert(std::move(pending.back()));
                pending.pop_back();
                if (!inserted)
                {
                    continue;
                }
                auto const& type = *position;
                if (!layoutless_target && !typeis< nvalue_slot >(type) && !typeis< dvalue_slot >(type) && !typeis< virtual_storage >(type))
                {
                    class_placement_info const& placement = co_await rpnx::querygraph::request< class_placement_info_query >(type);
                    interp.add_type_placement(type, placement);
                }

                detail::constexpr_antestatal_materialization::add_type_for_layout_scan(pending, type);

                if (!detail::constexpr_antestatal_materialization::type_might_have_layout(type))
                {
                    continue;
                }

                class_kind const kind = co_await rpnx::querygraph::request< class_type_query >(type);
                if (kind == class_kind::enum_)
                {
                    enum_info const& info = co_await rpnx::querygraph::request< enum_info_query >(type);
                    interp.add_enum_info(type, info);
                    continue;
                }
                if (kind == class_kind::flagset)
                {
                    flagset_info const& info = co_await rpnx::querygraph::request< flagset_info_query >(type);
                    interp.add_nominal_integer_type(type, info.bits);
                    continue;
                }
                if (kind == class_kind::union_ || kind == class_kind::variant)
                {
                    std::vector< type_symbol > alternatives = co_await rpnx::querygraph::request< fusion_alternatives_list_query >(type);
                    fusion_properties properties;
                    if (kind == class_kind::union_)
                    {
                        properties = (co_await rpnx::querygraph::request< union_info_query >(type)).properties;
                    }
                    else
                    {
                        properties = (co_await rpnx::querygraph::request< variant_info_query >(type)).properties;
                    }
                    for (type_symbol const& alternative : alternatives)
                    {
                        pending.push_back(alternative);
                    }
                    interp.add_fusion_definition(type, std::move(alternatives), std::move(properties));
                    if (!layoutless_target)
                    {
                        interp.add_fusion_layout(type, co_await rpnx::querygraph::request< fusion_layout_query >(type));
                    }
                    continue;
                }
                if (kind != class_kind::struct_)
                {
                    continue;
                }
                if (layoutless_target)
                {
                    std::vector< struct_field > fields = co_await rpnx::querygraph::request< struct_field_list_query >(type);
                    for (struct_field const& field : fields)
                    {
                        pending.push_back(field.type);
                    }
                    interp.add_struct_definition(type, std::move(fields));
                }
                else
                {
                    struct_layout layout = co_await rpnx::querygraph::request< struct_layout_query >(type);
                    for (struct_field_info const& field : layout.fields)
                    {
                        pending.push_back(field.type);
                    }
                    for (struct_base_layout_info const& base : layout.direct_bases)
                    {
                        pending.push_back(base.type);
                    }
                    for (struct_virtual_base_layout_info const& base : layout.virtual_bases)
                    {
                        pending.push_back(base.type);
                    }
                    interp.add_struct_layout(type, std::move(layout));
                }
            }
        }
    };

    /// Provides one querygraph-backed global antestatal static requested by the dependency scanner.
    auto provide_antestatal_global = [&](type_symbol const& symbol) -> rpnx::querygraph::coroutine< quxlang::constexpr_eval_v3_spec >::cosubroutine< void >
    {
        if (!(co_await rpnx::querygraph::request< global_is_antestatal_static_query >(symbol)))
        {
            throw quxlang::compiler_bug("constexpr interpreter requested non-antestatal global data: " + quxlang::to_string(symbol));
        }

        type_symbol const& type = co_await rpnx::querygraph::request< variable_type_query >(symbol);
        layout_types.insert(type);
        antestatal_value const& value = co_await rpnx::querygraph::request< antestatal_static_value_query >(symbol);
        dependencies const& dependencies = co_await rpnx::querygraph::request< direct_dependencies_query >(
            direct_dependencies_input{.symbol = symbol, .set = dependency_set::constexpr_});
        enqueue_layouts(dependencies.type_placements);
        enqueue_layouts(dependencies.struct_layouts);
        enqueue_layouts(dependencies.fusion_layouts);
        interp.add_constexpr_antestatal_global(symbol, type, value, false);
        for (auto const& [functanoid, location] : dependencies.functanoids)
        {
            enqueue_functanoid(functanoid);
        }
        enqueue_antestatal_globals(dependencies.antestatal_globals);
    };

    auto add_zero_initialized_global_storages = [&](dependencies const& dependencies) -> rpnx::querygraph::coroutine< quxlang::constexpr_eval_v3_spec >::cosubroutine< void >
    {
        for (type_symbol const& symbol : dependencies.global_roots)
        {
            if (typeis< static_local_ref >(symbol)) continue;
            initialization_type const init_type = co_await rpnx::querygraph::request< global_init_type_query >(symbol);
            if (init_type != initialization_type::init_trivial)
            {
                continue;
            }

            type_symbol const& type = co_await rpnx::querygraph::request< variable_type_query >(symbol);
            layout_types.insert(type);
            interp.add_zero_initialized_global(symbol, type);
        }
    };

    constexpr_routine_v3_result const& routine_result = co_await rpnx::querygraph::request< constexpr_routine_v3_query >(input);
    vmir2::functanoid_routine3 const& ir3 = routine_result.routine;
    dependencies const& root_dependencies = routine_result.direct_dependencies;
    if (input.expected_result_type.has_value() && !typeis< auto_temploidic >(*input.expected_result_type))
    {
        layout_types.insert(*input.expected_result_type);
    }
    // Local statics are provided from the enclosing body's publication instead of the global initializer.
    for (auto const& [symbol, local_dependencies] : routine_result.static_dependencies)
    {
        queued_antestatal_globals.emplace(symbol);
    }
    enqueue_layouts(root_dependencies.type_placements);
    enqueue_layouts(root_dependencies.struct_layouts);
    enqueue_layouts(root_dependencies.fusion_layouts);
    for (auto const& [functanoid, _] : root_dependencies.functanoids) enqueue_functanoid(functanoid);
    enqueue_antestatal_globals(root_dependencies.antestatal_globals);
    co_await add_zero_initialized_global_storages(root_dependencies);
    std::map< static_local_ref, constexpr_static const* > mutable_statics;
    for (const auto& [symbol, local_dependencies] : routine_result.static_dependencies)
    {
        auto const& localdata = *(co_await co_find_body_static< rpnx::querygraph::coroutine< constexpr_eval_v3_spec > >(input.context, symbol));
        bool const is_mutable = input.mutable_statics && localdata.mutation_result_id.has_value();
        layout_types.insert(localdata.type);
        enqueue_layouts(local_dependencies.type_placements);
        enqueue_layouts(local_dependencies.struct_layouts);
        enqueue_layouts(local_dependencies.fusion_layouts);
        if (typeis< antestatal_value >(localdata.value))
        {
            interp.add_constexpr_antestatal_global(type_symbol(symbol), localdata.type, as< antestatal_value >(localdata.value), is_mutable);
        }
        for (const auto& [functanoid, count] : local_dependencies.functanoids) enqueue_functanoid(functanoid);
        enqueue_antestatal_globals(local_dependencies.antestatal_globals);
        if (is_mutable)
        {
            mutable_statics.emplace(symbol, &localdata);
        }
    }
    interp.add_functanoid3_view(void_type{}, std::cref(ir3), root_dependencies.static_snapshots);

    while (!pending_functanoids.empty() || !pending_antestatal_globals.empty())
    {
        auto globals = std::exchange(pending_antestatal_globals, {});
        std::reverse(globals.begin(), globals.end());
        for (auto const* symbol : globals)
        {
            co_yield rpnx::querygraph::dependency< global_is_antestatal_static_query >(*symbol);
            co_yield rpnx::querygraph::dependency< variable_type_query >(*symbol);
            co_yield rpnx::querygraph::dependency< antestatal_static_value_query >(*symbol);
        }

        auto functions = std::exchange(pending_functanoids, {});
        std::reverse(functions.begin(), functions.end());
        for (auto const* symbol : functions)
        {
            co_yield rpnx::querygraph::dependency< symboid_query >(symbol->as< instanciation_reference >().temploid.templexoid);
        }
        std::vector< std::pair< type_symbol const*, rpnx::querygraph::request< vm_procedure3_query > > > routines;
        routines.reserve(functions.size());
        for (auto const* symbol : functions)
        {
            auto const& invocable = symbol->as< instanciation_reference >();
            auto const& symboid = co_await rpnx::querygraph::request< symboid_query >(invocable.temploid.templexoid);
            if (typeis< ast2_asm_procedure_declaration >(symboid) || typeis< ast2_extern_procedure >(symboid))
            {
                interp.add_constexpr_asm_procedure(*symbol);
                continue;
            }
            auto& request = routines.emplace_back(symbol, rpnx::querygraph::request< vm_procedure3_query >(invocable));
            co_yield rpnx::querygraph::dependency(request.second);
        }

        for (auto const* symbol : globals)
        {
            co_await provide_antestatal_global(*symbol);
        }
        for (auto& [symbol, request] : routines)
        {
            auto const& routine = co_await std::move(request);
            auto const& dependencies = co_await rpnx::querygraph::request< direct_dependencies_query >(
                direct_dependencies_input{.symbol = *symbol, .set = dependency_set::constexpr_});
            interp.add_functanoid3_view(*symbol, std::cref(routine), dependencies.static_snapshots);
            enqueue_layouts(dependencies.type_placements);
            enqueue_layouts(dependencies.struct_layouts);
            enqueue_layouts(dependencies.fusion_layouts);
            enqueue_antestatal_globals(dependencies.antestatal_globals);
            co_await add_zero_initialized_global_storages(dependencies);
            for (auto const& [dependency, _] : dependencies.functanoids) enqueue_functanoid(dependency);
        }
    }

    co_await add_queued_layouts();

    std::exception_ptr execution_exception;
    try
    {
        interp.exec3(void_type{});
    }
    catch (...)
    {
        execution_exception = std::current_exception();
    }
    if constexpr (QUXLANG_DEBUG_MESSAGES_ENABLED)
    {
        for (std::string const& debug_line : debug_lines)
        {
            co_yield rpnx::querygraph::debug_message("{}", debug_line);
        }
    }
    if (execution_exception)
    {
        std::rethrow_exception(execution_exception);
    }

    constexpr_result_v3 result;
    for (auto& [id, value] : interp.get_cr_antestatal_values())
    {
        result.values[id] = constexpr_value(std::move(value));
    }
    bool inferred_string = routine_result.deduced_type.has_value() && typeis< string_literal_type >(*routine_result.deduced_type);
    bool inferred_numeric = routine_result.deduced_type.has_value() && typeis< numeric_literal_type >(*routine_result.deduced_type);
    bool const expects_string_result = inferred_string || (input.expected_result_type.has_value() && detail::constexpr_antestatal_materialization::is_string_constant_type(*input.expected_result_type));
    bool const expects_numeric_result = inferred_numeric || (input.expected_result_type.has_value() &&
        quxlang::typeis< quxlang::readonly_constant >(*input.expected_result_type) &&
        quxlang::as< quxlang::readonly_constant >(*input.expected_result_type).kind == quxlang::constant_kind::numeric);
    for (auto& [id, value] : interp.get_cr_serialoid_values())
    {
        if (expects_string_result && id == constexpr_primary_result_id)
        {
            result.values[id] = constexpr_value(detail::constexpr_antestatal_materialization::decode_uintany_string(value.bytes));
        }
        else if (expects_numeric_result && id == constexpr_primary_result_id)
        {
            quxlang::constexpr_numeric numeric_result;
            numeric_result.bytes = detail::constexpr_antestatal_materialization::decode_uintany_string(value.bytes).bytes;
            result.values[id] = constexpr_value(std::move(numeric_result));
        }
        else
        {
            result.values[id] = constexpr_value(std::move(value));
        }
    }
    // The generator emits mutable objects in the same ordered storage-identity traversal.
    std::uint64_t mutation_result_id = constexpr_primary_result_id;
    for (const auto& [symbol, object] : mutable_statics)
    {
        auto updated = result.values.find(++mutation_result_id);
        if (updated != result.values.end() && updated->second != object->value) result.static_updates.emplace(symbol, updated->second);
    }
    result.deduced_type = routine_result.deduced_type;
    result.type_binding_result = routine_result.type_binding_result;
    co_return result;
}

/// Adapts multi-result antestatal constexpr evaluation to the legacy single-result query.
rpnx::querygraph::coroutine< quxlang::constexpr_eval_antestatal_spec > quxlang::constexpr_eval_antestatal_impl(constexpr_input2 input)
{
    auto const& result = co_await rpnx::querygraph::request< constexpr_eval_v3_query >(detail::constexpr_antestatal_materialization::make_v3_input(std::move(input)));
    if (result.values.contains(constexpr_primary_result_id))
    {
        co_return constexpr_value_as_antestatal(result.values.at(constexpr_primary_result_id));
    }
    throw compiler_bug("constexpr antestatal evaluation did not produce result id 0");
}
