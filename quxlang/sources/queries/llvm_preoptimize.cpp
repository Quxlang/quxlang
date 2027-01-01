// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include "llvm_lowering.hpp"
#include <quxlang/data/compilation_result.hpp>
#include <quxlang/llvm-backend.hpp>
#include <quxlang/llvm_type_dependencies.hpp>
#include <quxlang/queries/specs/llvm_function_module_spec.hpp>
#include <quxlang/queries/specs/llvm_preoptimize_spec.hpp>
#include <quxlang/queries/specs/llvm_unit_check_spec.hpp>
#include <quxlang/vmir2/routine_requirements.hpp>

#include <algorithm>
#include <functional>
#include <map>
#include <set>

namespace quxlang
{
    // Only local worklists use these references. The caller or the memoized query owns each symbol.
    using ordered_symbol_references = std::set< std::reference_wrapper< type_symbol const >, std::less< type_symbol > >;

    static void validate_llvm_unit(llvm_output_query_input const& input, std::vector< llvm_output_query_input > const& component_identities,
                                   backend_llvm_options const& options, llvm_component_entry const& entry, llvm_component_procedures const& ownership)
    {
        bool component_is_canonical = false;
        for (llvm_output_query_input const& identity : component_identities)
        {
            if (identity.output_name == input.output_name &&
                identity.stepping_index == input.stepping_index &&
                identity.component == input.component)
            {
                component_is_canonical = true;
                break;
            }
        }
        if (!component_is_canonical)
        {
            throw semantic_compilation_error(
                "LLVM component is not part of the configured output: " + llvm_output_component_name(input));
        }

        bool whole_component = input.unit.type_is< std::monostate >();
        if (!whole_component && !build_type_compiles_procedures(*options.build_type) && !build_type_preoptimizes_procedures(*options.build_type))
        {
            throw semantic_compilation_error("Procedure partition requested for a whole-component build type");
        }
        else if (input.unit.type_is< type_symbol >())
        {
            type_symbol const& procedure = input.unit.get_as< type_symbol >();
            if (!ownership.inlinable_functions.contains(procedure) && (procedure != entry.target_name || entry.root_routine != llvm_backend::root_routine_emission::definition))
            {
                throw semantic_compilation_error("Procedure is not owned by this LLVM component: " + to_string(procedure));
            }
        }
    }
} // namespace quxlang

rpnx::querygraph::coroutine< quxlang::llvm_unit_check_spec > quxlang::llvm_unit_check_impl(llvm_output_query_input const& input)
{
    // All frontend validation is shared across the procedure partitions of a component.
    co_yield rpnx::querygraph::dependency< llvm_component_implicit_types_query >(llvm_component_query_input{input.output_name, input.component});
    co_yield rpnx::querygraph::dependency< output_llvm_type_ordinals_query >(input.output_name);
    llvm_component_query_input component_key{input.output_name, input.component};
    auto const& component_identities = co_await rpnx::querygraph::request< llvm_output_component_identities_query >(input.output_name);
    auto const& options = co_await rpnx::querygraph::request< output_llvm_backend_options_query >(input.output_name);
    auto const& entry = co_await rpnx::querygraph::request< llvm_component_entry_query >(component_key);
    auto const& ownership = co_await rpnx::querygraph::request< llvm_component_procedures_query >(component_key);
    validate_llvm_unit(input, component_identities, options, entry, ownership);
    co_await rpnx::querygraph::request< llvm_component_implicit_types_query >(component_key);
    co_await rpnx::querygraph::request< llvm_component_imports_query >(component_key);
    co_await rpnx::querygraph::request< output_llvm_type_ordinals_query >(input.output_name);
    co_await rpnx::querygraph::request< output_build_settings_query >(input.output_name);
    co_await rpnx::querygraph::request< indexed_source_bundle_query >(std::monostate{});
    if (input.component == llvm_output_component::early_init)
    {
        co_await rpnx::querygraph::request< llvm_compiler_builtin_manifest_query >(input.output_name);
    }
    machine_target_info const& machine = co_await rpnx::querygraph::request< machine_info_query >(std::monostate{});
    std::vector< cpu_stepping_configuration > const& steppings = co_await rpnx::querygraph::request< output_steppings_query >(input.output_name);
    llvm_backend::llvm_compilation_target_for_stepping(machine, *options.build_type, steppings.at(input.stepping_index));
    co_return true;
}

template < rpnx::querygraph::query_handler_spec_c HandlerSpec >
auto quxlang::lower_llvm_unit(llvm_output_query_input const& input) -> typename rpnx::querygraph::coroutine< HandlerSpec >::template cosubroutine< rpnx::cow< llvm_backend::llvm_preoptimized_unit > >
{
    llvm_component_query_input component_key{input.output_name, input.component};
    auto const& component_identities = co_await rpnx::querygraph::request< llvm_output_component_identities_query >(input.output_name);
    auto const& options = co_await rpnx::querygraph::request< output_llvm_backend_options_query >(input.output_name);
    auto const& entry = co_await rpnx::querygraph::request< llvm_component_entry_query >(component_key);
    auto const& ownership = co_await rpnx::querygraph::request< llvm_component_procedures_query >(component_key);
    validate_llvm_unit(input, component_identities, options, entry, ownership);
    auto const& component_objects = co_await rpnx::querygraph::request< llvm_component_objects_query >(component_key);
    auto const& component_roots = co_await rpnx::querygraph::subquery_request< llvm_component_type_roots >(component_key, std::monostate{});
    auto const& implicit_types = co_await rpnx::querygraph::request< llvm_component_implicit_types_query >(component_key);
    auto const& imports = co_await rpnx::querygraph::request< llvm_component_imports_query >(component_key);
    auto const& ordinals = co_await rpnx::querygraph::request< output_llvm_type_ordinals_query >(input.output_name);
    bool const whole_component = input.unit.type_is< std::monostate >();
    bool const early_init = input.component == llvm_output_component::early_init;
    machine_target_info const& machine = co_await rpnx::querygraph::request< machine_info_query >(std::monostate{});
    std::vector< cpu_stepping_configuration > const& steppings = co_await rpnx::querygraph::request< output_steppings_query >(input.output_name);
    class_placement_info pointer_placement{.size = machine.pointer_size_bytes(), .alignment = machine.pointer_align()};
    llvm_backend::llvm_compilable_unit compilable;
    compilable.struct_phase_assignment_capacity = co_await rpnx::querygraph::subquery_request< llvm_struct_phase_assignment_capacity >(input.output_name, std::monostate{});
    compilable.target_name = entry.target_name;
    compilable.place_definitions_in_stepping_section = is_executable_output(entry.kind);
    compilable.suffix_generated_function_symbols = !early_init;
    compilable.definitions_are_coalescible = !early_init;
    compilable.emit_process_entrypoint = early_init;
    compilable.root_routine = entry.root_routine;
    compilable.defines_compiler_builtin_objects = early_init;
    compilable.whole_module_output_kind = entry.kind;
    compilable.executable_entry_symbol = entry.executable_entry_symbol;
    compilable.post_detect_functanoid = entry.post_detect_functanoid;
    compilable.unit_test_objects = llvm_backend::unit_test_object_emission::external_declarations;
    compilable.runtime_procedures = ownership.runtime_procedures;
    compilable.stepping_index = input.stepping_index;
    compilable.machine_target = llvm_backend::llvm_compilation_target_for_stepping(machine, *options.build_type, steppings.at(input.stepping_index));
    compilable.machine_target.policies = (co_await rpnx::querygraph::request< output_build_settings_query >(input.output_name)).policies;
    compilable.whole_module = !input.unit.type_is< type_symbol >();
    compilable.partitioned = !whole_component;
    compilable.owns_support_data = compilable.whole_module;
    llvm_output_query_input component = input;
    component.unit = std::monostate{};
    compilable.support_symbol_suffix = "$" + llvm_output_component_name(component);
    compilable.type_index_ordinals = ordinals;
    if (early_init && compilable.place_definitions_in_stepping_section && compilable.owns_support_data)
    {
        auto const& detectors = co_await rpnx::querygraph::request< llvm_attribute_detectors_query >(input.output_name);
        compilable.stepping_support = llvm_backend::cpu_stepping_support{.steppings = steppings, .attribute_detectors = detectors};
    }
    if ((early_init || input.component == llvm_output_component::main_program) && entry.kind == output_kind::benchmark_suite)
    {
        auto const& output = co_await rpnx::querygraph::request< output_binary_information_query >(input.output_name);
        compilable.benchmarks = co_await rpnx::querygraph::request< benchmark_entries_query >(output.module_names);
    }
    if (input.unit.type_is< llvm_support_data_unit >())
    {
        compilable.root_routine = llvm_backend::root_routine_emission::external_declaration;
    }
    if (input.unit.type_is< type_symbol >())
    {
        compilable.target_name = input.unit.get_as< type_symbol >();
        compilable.root_is_component_local = compilable.target_name != entry.target_name && !ownership.assembly_referenced_procedures.contains(compilable.target_name);
        compilable.root_routine = llvm_backend::root_routine_emission::definition;
        compilable.emit_process_entrypoint = false;
        compilable.defines_compiler_builtin_objects = false;
        compilable.unit_test_objects = llvm_backend::unit_test_object_emission::external_declarations;
    }
    ordered_symbol_references routines;
    std::set< type_symbol > constants;
    std::set< type_symbol > objects;
    ordered_symbol_references asm_interfaces;
    std::set< type_symbol > type_roots;
    auto add_object = [&](type_symbol const& symbol, llvm_object_info const& object)
    {
        compilable.object_reference_types.emplace(symbol, object.type);
        compilable.object_reference_alignments.emplace(symbol, object.alignment);
        if (compilable.owns_support_data && build_type_has_debug_information(compilable.machine_target.build_type) && object.declaration_location)
        {
            compilable.object_declaration_locations.emplace(symbol, *object.declaration_location);
        }
        if (object.initialization)
        {
            compilable.global_init_types.emplace(symbol, *object.initialization);
        }
    };
    if (compilable.owns_support_data)
    {
        routines.insert(ownership.inlinable_functions.begin(), ownership.inlinable_functions.end());
        routines.insert(entry.target_name);
        asm_interfaces.insert(ownership.asm_callable_interfaces.begin(), ownership.asm_callable_interfaces.end());
        compilable.assembly_referenced_procedures = ownership.assembly_referenced_procedures;
        for (auto const& [symbol, object] : component_objects)
        {
            add_object(symbol, object);
            if (object.constant)
            {
                constants.insert(symbol);
            }
        }
        for (type_symbol const& routine : routines)
        {
            co_yield rpnx::querygraph::dependency< procedure_linksymbol_query >(ast2_procedure_ref{.cc = "", .functanoid = routine});
        }
    }
    else
    {
        routines.insert(compilable.target_name);
        dependencies const& direct = co_await rpnx::querygraph::request< direct_dependencies_query >(direct_dependencies_input{.symbol = compilable.target_name, .set = dependency_set::native});
        for (std::set< type_symbol > const* types : {&direct.type_placements, &direct.struct_layouts, &direct.struct_runtime_infos, &direct.fusion_layouts})
        {
            type_roots.insert(types->begin(), types->end());
        }
        objects.insert(direct.global_roots.begin(), direct.global_roots.end());
        for (std::pair< type_symbol const, std::optional< source_location > > const& call : direct.functanoids)
        {
            if (call.first == entry.target_name || ownership.inlinable_functions.contains(call.first))
            {
                routines.insert(call.first);
            }
            if (ownership.asm_callable_interfaces.contains(call.first))
            {
                asm_interfaces.insert(call.first);
            }
        }
        for (vmir_runtime_dependency dependency : direct.runtime_dependencies)
        {
            llvm_backend::runtime_procedure_reference reference{.procedure = llvm_backend::runtime_procedure_from_dependency(dependency)};
            routines.insert(ownership.runtime_procedures.at(reference));
        }
        for (type_symbol const& constant : direct.antestatal_globals)
        {
            auto object = component_objects.find(constant);
            if (object != component_objects.end() && object->second.constant)
            {
                constants.insert(constant);
            }
        }
        for (static_snapshot_ref const& snapshot : direct.static_snapshots)
        {
            constants.insert(snapshot);
        }
        objects.insert(constants.begin(), constants.end());
        for (auto const& symbol : objects)
        {
            auto object = component_objects.find(symbol);
            if (object != component_objects.end())
            {
                add_object(symbol, object->second);
            }
        }
    }
    // Tests have declaration symbols. Ordinary procedures have instantiation symbols.
    auto is_test = [](type_symbol const& symbol)
    {
        return symbol.type_is< subsymbol >() || symbol.type_is< submember >();
    };
    if (entry.kind == output_kind::unit_test_suite && input.component != llvm_output_component::post_detect &&
        (compilable.owns_support_data || std::ranges::any_of(routines, is_test)))
    {
        auto const& tests = co_await rpnx::querygraph::request< llvm_output_unit_tests_query >(input.output_name);
        for (auto const& test : tests)
        {
            if (compilable.owns_support_data || (test.procedure_symbol && routines.contains(*test.procedure_symbol)))
            {
                compilable.unit_tests.push_back(test);
            }
        }
    }
    // Lowered procedures carry their required snapshots even when a logical
    // procedure owns the snapshot identity and has no executable native body.
    std::map< static_snapshot_ref, vmir2::localdata_entry const* > snapshots;
    for (type_symbol const& procedure : routines)
    {
        auto const& name = co_await rpnx::querygraph::request< procedure_linksymbol_query >({.cc = "", .functanoid = procedure});
        compilable.procedure_linksymbols.emplace(procedure, name);
        vmir2::functanoid_routine3 const* routine;
        if (is_test(procedure))
        {
            routine = &(co_await rpnx::querygraph::request< unit_test_vmir_query >(procedure));
        }
        else
        {
            routine = &(co_await rpnx::querygraph::request< vm_procedure3_query >(procedure.get_as< instanciation_reference >()));
        }
        if (procedure != entry.target_name || entry.root_routine == llvm_backend::root_routine_emission::definition)
        {
            compilable.procedure_declarations.emplace(procedure, routine);
        }
        if (procedure == compilable.target_name)
        {
            compilable.target_code = routine;
        }
        else if (whole_component && ownership.inlinable_functions.contains(procedure))
        {
            compilable.inlinable_functions.emplace(procedure, *routine);
        }
        if (!compilable.owns_support_data)
        {
            for (vmir2::routine_parameter const& parameter : routine->parameters.positional)
            {
                type_roots.insert(parameter.type);
            }
            for (std::pair< std::string const, vmir2::routine_parameter > const& parameter : routine->parameters.named)
            {
                type_roots.insert(parameter.second.type);
            }
        }
        for (std::pair< static_snapshot_ref const, vmir2::localdata_entry > const& snapshot : routine->static_snapshots)
        {
            if (constants.contains(snapshot.first)) snapshots.emplace(snapshot.first, &snapshot.second);
        }
    }
    if (compilable.owns_support_data)
    {
        for (type_symbol const& symbol : ownership.asm_functions)
        {
            auto const& name = co_await rpnx::querygraph::request< procedure_linksymbol_query >({.cc = "", .functanoid = symbol});
            compilable.procedure_linksymbols.emplace(symbol, name);
            compilable.asm_functions.emplace(symbol, co_await rpnx::querygraph::request< asm_procedure_from_symbol_query >(symbol));
        }
    }
    for (type_symbol const& symbol : asm_interfaces)
    {
        auto const& declaration = symbol.as< instanciation_reference >().temploid.templexoid;
        auto const& name = co_await rpnx::querygraph::request< procedure_linksymbol_query >({.cc = "", .functanoid = declaration});
        compilable.procedure_linksymbols.emplace(symbol, name);
        auto external = imports.find(symbol);
        if (external != imports.end())
        {
            compilable.extern_procedures.insert(symbol);
            compilable.extern_procedure_libraries.emplace(symbol, external->second.library);
            if (external->second.optional)
            {
                compilable.optional_extern_procedures.insert(symbol);
            }
            if (external->second.version)
            {
                compilable.extern_procedure_versions.emplace(symbol, *external->second.version);
            }
        }
        asm_procedure const& procedure = co_await rpnx::querygraph::request< asm_procedure_from_symbol_query >(symbol);
        compilable.asm_callable_interfaces.emplace(symbol, *procedure.callable_interface);
        if (!compilable.owns_support_data)
        {
            for (asm_argument_binding const& parameter : procedure.callable_interface->args)
            {
                type_roots.insert(parameter.type);
            }
            if (procedure.callable_interface->return_type.has_value())
            {
                type_roots.insert(*procedure.callable_interface->return_type);
            }
        }
    }
    for (type_symbol const& symbol : constants)
    {
        if (symbol.type_is< static_snapshot_ref >())
        {
            static_snapshot_ref const& snapshot = symbol.get_as< static_snapshot_ref >();
            compilable.antestatal_constants.emplace(symbol, snapshots.at(snapshot)->value);
        }
        else
        {
            compilable.antestatal_constants.emplace(symbol, co_await rpnx::querygraph::request< antestatal_static_value_query >(symbol));
        }
    }
    if (!compilable.owns_support_data)
    {
        for (std::pair< type_symbol const, type_symbol > const& object : compilable.object_reference_types)
        {
            type_roots.insert(object.second);
        }
    }
    std::set< type_symbol > seen_types;
    auto enqueue_type = [&](type_symbol const& type)
    {
        if (!compilable.owns_support_data && !seen_types.contains(type))
        {
            type_roots.insert(type);
        }
    };
    // Support data needs the complete closure. Merge its two disjoint, ordered sets in place.
    auto root = component_roots.types.begin();
    auto implicit = implicit_types.begin();
    auto next_type = [&]() -> type_symbol const*
    {
        if (!compilable.owns_support_data)
        {
            if (type_roots.empty())
            {
                return nullptr;
            }
            return &*seen_types.insert(type_roots.extract(type_roots.begin())).position;
        }
        if (root != component_roots.types.end() && (implicit == implicit_types.end() || *root < *implicit))
        {
            return &*root++;
        }
        return implicit == implicit_types.end() ? nullptr : &*implicit++;
    };
    while (auto const* next = next_type())
    {
        type_symbol const& type = *next;
        bool const placement = llvm_backend::visit_storage_type_dependencies(type, enqueue_type);
        if (!compilable.owns_support_data && !component_roots.types.contains(type) && !implicit_types.contains(type))
        {
            continue;
        }
        if (placement)
        {
            if (type.type_is< size_type >() || type.type_is< address_type >())
            {
                compilable.type_placements.emplace(type, std::cref(pointer_placement));
            }
            else
            {
                compilable.type_placements.emplace(type, co_await rpnx::querygraph::request< class_placement_info_query >(type));
            }
        }
        if (!llvm_backend::requires_type_declaration(type))
        {
            continue;
        }
        auto const& requirements = co_await rpnx::querygraph::request< llvm_type_declaration_query >(type);
        if (requirements.interface_slots)
        {
            std::vector< interface_slot > const& slots = co_await rpnx::querygraph::request< interface_slot_list_query >(type);
            compilable.interface_slots.emplace(type, std::cref(slots));
            for (interface_slot const& slot : slots)
            {
                for (type_symbol const& parameter : slot.key.concrete_params.positional)
                {
                    enqueue_type(parameter);
                }
                for (std::pair< std::string const, type_symbol > const& parameter : slot.key.concrete_params.named)
                {
                    enqueue_type(parameter.second);
                }
                if (slot.key.concrete_return_type.has_value())
                {
                    enqueue_type(*slot.key.concrete_return_type);
                }
            }
        }
        if (requirements.layout == class_kind::enum_)
        {
            compilable.enum_infos.emplace(type, co_await rpnx::querygraph::request< enum_info_query >(type));
        }
        if (requirements.layout == class_kind::flagset)
        {
            compilable.flagset_infos.emplace(type, co_await rpnx::querygraph::request< flagset_info_query >(type));
        }
        if (requirements.layout == class_kind::struct_)
        {
            struct_layout const& layout = co_await rpnx::querygraph::request< struct_layout_query >(type);
            compilable.struct_layouts.emplace(type, layout);
            if (requirements.trivially_relocatable)
            {
                compilable.trivially_relocatable_types.insert(type);
            }
            for (struct_field_info const& field : layout.fields)
            {
                enqueue_type(field.type);
            }
            for (struct_base_layout_info const& base : layout.direct_bases)
            {
                enqueue_type(base.type);
            }
            for (struct_virtual_base_layout_info const& base : layout.virtual_bases)
            {
                enqueue_type(base.type);
            }
        }
        if (component_roots.runtime_types.contains(type))
        {
            struct_runtime_info const& runtime = co_await rpnx::querygraph::request< struct_runtime_info_query >(type);
            compilable.struct_runtime_infos.emplace(type, runtime);
            for (struct_runtime_subobject const& subobject : runtime.subobjects)
            {
                enqueue_type(subobject.type);
            }
            for (struct_phase_descriptor_group const& group : runtime.descriptor_groups)
            {
                enqueue_type(group.phase.active_type);
            }
            for (struct_runtime_cast_record const& cast : runtime.cast_records)
            {
                enqueue_type(cast.target_type);
            }
        }
        if (requirements.layout == class_kind::union_)
        {
            union_info const& info = co_await rpnx::querygraph::request< union_info_query >(type);
            compilable.union_infos.emplace(type, info);
            for (union_option_info const& option : info.options)
            {
                enqueue_type(option.type);
            }
        }
        if (requirements.layout == class_kind::variant)
        {
            variant_info const& info = co_await rpnx::querygraph::request< variant_info_query >(type);
            compilable.variant_infos.emplace(type, info);
            for (type_symbol const& alternative : info.alternatives)
            {
                enqueue_type(alternative);
            }
        }
        if (requirements.layout == class_kind::union_ || requirements.layout == class_kind::variant)
        {
            compilable.fusion_layouts.emplace(type, co_await rpnx::querygraph::request< fusion_layout_query >(type));
        }
    }
    rpnx::cow< vmir2::source_index > const& source_index = co_await rpnx::querygraph::request< indexed_source_bundle_query >(std::monostate{});
    compilable.source_index = &source_index.get();
    if (input.component == llvm_output_component::early_init && compilable.owns_support_data)
    {
        std::map< type_symbol, type_symbol > const& compiler_builtin_manifest =
            co_await rpnx::querygraph::request< llvm_compiler_builtin_manifest_query >(input.output_name);
        bool references_unit_test_object = false;
        for (std::pair< type_symbol const, type_symbol > const& object_type : compiler_builtin_manifest)
        {
            compilable.object_reference_types.insert_or_assign(object_type.first, object_type.second);
            compilable.global_init_types.insert_or_assign(
                object_type.first,
                initialization_type::init_compiler_builtin);
            references_unit_test_object =
                references_unit_test_object || llvm_backend::is_unit_test_object_symbol(object_type.first);
        }
        if (references_unit_test_object)
        {
            compilable.unit_test_objects = llvm_backend::unit_test_object_emission::definitions;
        }
    }
    llvm_backend::llvm_backend backend;
    if (build_type_compiles_procedures(*options.build_type))
    {
        co_return rpnx::cow< llvm_backend::llvm_preoptimized_unit >(backend.preoptimize(compilable, {}));
    }
    std::set< type_symbol > local_symbols;
    if (compilable.owns_support_data)
    {
        for (auto const& object : component_objects)
        {
            if (co_await rpnx::querygraph::request< llvm_global_is_local_to_component_query >({component_key, object.first}))
            {
                local_symbols.insert(object.first);
            }
        }
        // Module assembly needs a linkable name even when it is the only user of the object.
        for (type_symbol const& assembly : ownership.asm_functions)
        {
            dependencies const& direct = co_await rpnx::querygraph::request< direct_dependencies_query >({.symbol = assembly, .set = dependency_set::native});
            for (type_symbol const& object : direct.global_roots)
            {
                local_symbols.erase(object);
            }
        }
    }
    if (compilable.root_is_component_local && (co_await rpnx::querygraph::request< llvm_procedure_is_local_to_component_query >({component_key, compilable.target_name})))
    {
        local_symbols.insert(compilable.target_name);
    }
    if (whole_component)
    {
        for (type_symbol const& procedure : ownership.inlinable_functions)
        {
            if (co_await rpnx::querygraph::request< llvm_procedure_is_local_to_component_query >({component_key, procedure}))
            {
                local_symbols.insert(procedure);
            }
        }
    }
    co_return rpnx::cow< llvm_backend::llvm_preoptimized_unit >(backend.preoptimize(compilable, local_symbols));
}

rpnx::querygraph::coroutine< quxlang::llvm_function_module_spec > quxlang::llvm_function_module_impl(llvm_output_query_input const& input)
{
    if (!input.unit.type_is< type_symbol >())
    {
        throw compiler_bug("LLVM function module requires a procedure identity");
    }
    co_return co_await lower_llvm_unit< llvm_function_module_spec >(input);
}

rpnx::querygraph::coroutine< quxlang::llvm_preoptimize_spec > quxlang::llvm_preoptimize_impl(llvm_output_query_input const& input)
{
    backend_llvm_options const& options = co_await rpnx::querygraph::request< output_llvm_backend_options_query >(input.output_name);
    auto module_request = [&](type_symbol const& procedure)
    {
        return rpnx::querygraph::request< llvm_function_module_query >(llvm_output_query_input{
            .output_name = input.output_name, .stepping_index = input.stepping_index, .component = input.component, .unit = procedure});
    };
    if (build_type_preoptimizes_procedures(*options.build_type) && input.unit.type_is< std::monostate >())
    {
        llvm_component_query_input key{input.output_name, input.component};
        auto const& entry = co_await rpnx::querygraph::request< llvm_component_entry_query >(key);
        auto const& ownership = co_await rpnx::querygraph::request< llvm_component_procedures_query >(key);
        ordered_symbol_references procedures(ownership.inlinable_functions.begin(), ownership.inlinable_functions.end());
        if (entry.root_routine == llvm_backend::root_routine_emission::definition && !ownership.asm_functions.contains(entry.target_name))
        {
            procedures.insert(entry.target_name);
        }
        for (type_symbol const& procedure : procedures)
        {
            co_yield rpnx::querygraph::dependency(module_request(procedure));
        }
        llvm_output_query_input support_input = input;
        support_input.unit = llvm_support_data_unit{};
        auto support = co_await lower_llvm_unit< llvm_preoptimize_spec >(support_input);
        std::vector< std::reference_wrapper< llvm_backend::llvm_preoptimized_unit const > > definitions;
        definitions.reserve(procedures.size());
        for (type_symbol const& procedure : procedures)
        {
            auto const& definition = co_await module_request(procedure);
            definitions.emplace_back(std::cref(definition.get()));
        }
        co_return rpnx::cow< llvm_backend::llvm_preoptimized_unit >(llvm_backend::aggregate_function_modules(support.get(), definitions));
    }
    if (*options.build_type != build_type::quick || !input.unit.type_is< type_symbol >())
    {
        co_return co_await lower_llvm_unit< llvm_preoptimize_spec >(input);
    }

    llvm_component_query_input key{input.output_name, input.component};
    auto const& entry = co_await rpnx::querygraph::request< llvm_component_entry_query >(key);
    auto const& ownership = co_await rpnx::querygraph::request< llvm_component_procedures_query >(key);
    auto const& root = input.unit.get_as< type_symbol >();
    ordered_symbol_references seen{std::cref(root)};
    std::vector< type_symbol const* > modules{&root};
    co_yield rpnx::querygraph::dependency(module_request(root));

    // Quick builds import two levels of direct calls. Each round appends the next level in linker order.
    std::size_t first = 0;
    for (unsigned depth = 0; depth < 2; ++depth)
    {
        std::size_t const end = modules.size();
        for (; first < end; ++first)
        {
            auto const& direct = co_await rpnx::querygraph::request< direct_dependencies_query >({.symbol = *modules[first], .set = dependency_set::native});
            ordered_symbol_references calls;
            for (auto const& [callee, location] : direct.functanoids)
            {
                calls.insert(callee);
            }
            for (auto dependency : direct.runtime_dependencies)
            {
                llvm_backend::runtime_procedure_reference reference{.procedure = llvm_backend::runtime_procedure_from_dependency(dependency)};
                calls.insert(ownership.runtime_procedures.at(reference));
            }
            for (type_symbol const& call : calls)
            {
                if ((call == entry.target_name || ownership.inlinable_functions.contains(call)) && seen.insert(call).second)
                {
                    modules.push_back(&call);
                    co_yield rpnx::querygraph::dependency(module_request(call));
                }
            }
        }
    }
    auto const& root_module = co_await module_request(root);
    if (modules.size() == 1)
    {
        co_return root_module;
    }
    std::vector< std::reference_wrapper< llvm_backend::llvm_preoptimized_unit const > > imports;
    imports.reserve(modules.size() - 1);
    for (std::size_t index = 1; index < modules.size(); ++index)
    {
        auto const& imported = co_await module_request(*modules[index]);
        imports.emplace_back(std::cref(imported.get()));
    }
    co_return rpnx::cow< llvm_backend::llvm_preoptimized_unit >(llvm_backend::import_function_modules(root_module.get(), imports));
}
