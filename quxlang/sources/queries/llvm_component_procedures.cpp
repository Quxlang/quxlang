// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/ast2/ast2_entity.hpp>
#include <quxlang/data/contextual_type_reference.hpp>
#include <quxlang/exception.hpp>
#include <quxlang/llvm-backend.hpp>
#include <quxlang/manipulators/typeutils.hpp>
#include <quxlang/queries/specs/llvm_component_procedures_spec.hpp>
#include <quxlang/queries/vmir_dependencies.hpp>
#include <quxlang/vmir2/routine_requirements.hpp>

#include <algorithm>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <type_traits>
#include <utility>
#include <vector>

#include "query_helpers.hpp"

rpnx::querygraph::coroutine< quxlang::llvm_procedure_prefetch_spec > quxlang::llvm_procedure_prefetch_impl(type_symbol const& symbol)
{
    type_symbol const* scan = &symbol;
    if (symbol.type_is< instanciation_reference >())
    {
        auto const& declaration = symbol.as< instanciation_reference >().temploid.templexoid;
        auto const& symboid = co_await rpnx::querygraph::request< symboid_query >(declaration);
        if (symboid.type_is< ast2_extern_procedure >())
        {
            co_return std::monostate{};
        }
        if (symboid.type_is< ast2_asm_procedure_declaration >())
        {
            scan = &declaration;
        }
    }
    auto const& direct = co_await rpnx::querygraph::request< direct_dependencies_query >({.symbol = *scan, .set = dependency_set::native});
    // Recursive calls can form cycles. Only the ordered procedure traversal awaits the callees.
    for (auto const& [callee, location] : direct.functanoids)
    {
        co_yield rpnx::querygraph::dependency< llvm_procedure_prefetch_query >(callee);
    }
    for (auto const& global : direct.antestatal_globals)
    {
        co_yield rpnx::querygraph::dependency< llvm_procedure_prefetch_query >(global);
    }
    co_return std::monostate{};
}

rpnx::querygraph::coroutine< quxlang::llvm_runtime_procedure_spec > quxlang::llvm_runtime_procedure_impl(llvm_backend::runtime_procedure procedure)
{
    auto failure = [procedure](std::string message)
    {
        if (procedure == llvm_backend::runtime_procedure::panic)
        {
            return semantic_compilation_error("Native PANIC lowering requires MODULE(RUNTIME)::PANIC");
        }
        return semantic_compilation_error(std::move(message));
    };
    auto const& target = co_await rpnx::querygraph::request< target_configuration_query >(std::monostate{});
    if (!target.module_configurations.contains("RUNTIME"))
    {
        throw failure("Native ASSERT lowering requires MODULE(RUNTIME)::ASSERT_FAIL");
    }
    auto const& uintpointer_type = co_await rpnx::querygraph::request< uintpointer_type_query >(std::monostate{});
    auto const& resolved = co_await rpnx::querygraph::request< lookup_query >(contextual_type_reference{
        .context = absolute_module_reference{.module_name = "RUNTIME"},
        .type = llvm_backend::runtime_procedure_initialization(procedure, uintpointer_type),
    });
    if (!resolved)
    {
        throw failure("Could not resolve runtime procedure: " + to_string(llvm_backend::runtime_procedure_initializee(procedure)));
    }
    if (resolved->type_is< instanciation_reference >())
    {
        co_return *resolved;
    }
    if (!resolved->type_is< initialization_reference >())
    {
        throw failure("Runtime procedure did not resolve to an initialization reference: " + to_string(llvm_backend::runtime_procedure_initializee(procedure)));
    }
    auto const& routine = co_await rpnx::querygraph::request< instanciation_query >(resolved->as< initialization_reference >());
    if (!routine)
    {
        throw failure("Could not initialize runtime procedure: " + to_string(llvm_backend::runtime_procedure_initializee(procedure)));
    }
    co_return type_symbol(*routine);
}

rpnx::querygraph::coroutine< quxlang::llvm_component_procedures_spec > quxlang::llvm_component_procedures_impl(llvm_component_query_input const& input)
{
    auto const& entry = co_await rpnx::querygraph::request< llvm_component_entry_query >(input);
    bool const early_init = input.component == llvm_output_component::early_init;
    bool const main_program = input.component == llvm_output_component::main_program;
    bool const stepped_output = is_executable_output(entry.kind);
    vm_procedure3_query::input_type const entry_functanoid = entry.target_name.as< instanciation_reference >();
    co_yield rpnx::querygraph::dependency< vm_procedure3_query >(entry_functanoid);
    if (entry.root_routine == llvm_backend::root_routine_emission::definition)
    {
        co_yield rpnx::querygraph::dependency< llvm_procedure_prefetch_query >(entry.target_name);
    }

    llvm_component_procedures procedures;
    llvm_type_roots type_roots;
    llvm_object_roots objects;
    if (main_program && entry.kind == output_kind::unit_test_suite)
    {
        auto const& tests = co_await rpnx::querygraph::request< llvm_output_unit_tests_query >(input.output_name);
        for (auto const& test : tests)
        {
            if (test.procedure_symbol)
            {
                procedures.inlinable_functions.insert(*test.procedure_symbol);
                co_yield rpnx::querygraph::dependency< llvm_procedure_prefetch_query >(*test.procedure_symbol);
            }
        }
    }
    if ((early_init || main_program) && entry.kind == output_kind::benchmark_suite)
    {
        auto const& output = co_await rpnx::querygraph::request< output_binary_information_query >(input.output_name);
        auto const& benchmarks = co_await rpnx::querygraph::request< benchmark_entries_query >(output.module_names);
        for (auto const& benchmark : benchmarks)
        {
            procedures.inlinable_functions.insert(benchmark.procedure_symbol);
            co_yield rpnx::querygraph::dependency< llvm_procedure_prefetch_query >(benchmark.procedure_symbol);
        }
    }

    // Only the original tests and benchmarks are roots. Their callees enter the worklist below.
    std::vector< type_symbol const* > roots;
    roots.reserve(procedures.inlinable_functions.size());
    for (auto const& procedure : procedures.inlinable_functions)
    {
        roots.push_back(&procedure);
    }

    // The set owns each discovered symbol. Traceback paths share their prefixes until an error needs them.
    struct call_site
    {
        type_symbol const* symbol;
        std::optional< type_symbol > caller_override;
        std::optional< source_location > location;
        call_site const* parent;
    };
    std::deque< call_site > calls;
    std::vector< call_site const* > pending_functanoids;
    std::set< llvm_backend::runtime_procedure_reference > pending_runtime_procedures;
    std::vector< type_symbol const* > pending_antestatal_dependency_scans;
    std::set< type_symbol > queued_struct_runtime_infos;
    std::vector< type_symbol const* > pending_struct_runtime_infos;

    auto enqueue_functanoid = [&](type_symbol const& caller, type_symbol const& symbol, std::optional< source_location > const& location, call_site const* parent)
    {
        if (!symbol.type_is< instanciation_reference >())
        {
            throw compiler_bug("Output dependency scan returned a non-instanciation reference: " + to_string(symbol));
        }
        if (symbol == entry.target_name)
        {
            return;
        }
        auto [position, inserted] = procedures.inlinable_functions.insert(symbol);
        if (inserted)
        {
            // An ordinary call's parent already owns its name. Roots and assembly declarations supply their own.
            std::optional< type_symbol > caller_override;
            if (!parent || parent->symbol != &caller)
            {
                caller_override = caller;
            }
            calls.push_back({&*position, std::move(caller_override), location, parent});
            pending_functanoids.push_back(&calls.back());
        }
    };

    auto enqueue_references = [&](type_symbol const& caller, dependencies const& direct, call_site const* parent)
    {
        for (auto const& [symbol, location] : direct.functanoids)
        {
            enqueue_functanoid(caller, symbol, location, parent);
        }
        for (auto dependency : direct.runtime_dependencies)
        {
            llvm_backend::runtime_procedure_reference reference{.procedure = llvm_backend::runtime_procedure_from_dependency(dependency)};
            if (!procedures.runtime_procedures.contains(reference))
            {
                pending_runtime_procedures.insert(reference);
            }
        }
        for (auto const& symbol : direct.antestatal_globals)
        {
            auto [position, inserted] = objects.antestatal_globals.insert(symbol);
            if (inserted)
            {
                pending_antestatal_dependency_scans.push_back(&*position);
            }
        }
        for (auto const& type : direct.struct_runtime_infos)
        {
            auto [position, inserted] = queued_struct_runtime_infos.insert(type);
            if (inserted)
            {
                pending_struct_runtime_infos.push_back(&*position);
            }
        }
        objects.globals.insert(direct.global_roots.begin(), direct.global_roots.end());
        type_roots.types.insert(direct.type_placements.begin(), direct.type_placements.end());
        type_roots.types.insert(direct.struct_layouts.begin(), direct.struct_layouts.end());
        type_roots.types.insert(direct.fusion_layouts.begin(), direct.fusion_layouts.end());
    };

    auto record_routine = [&](type_symbol const& symbol, vmir2::functanoid_routine3 const& routine, dependencies const& direct, call_site const* parent)
    {
        enqueue_references(symbol, direct, parent);
        vmir2::routine_dependency_path const path{routine, dependency_set::native};
        type_roots.materialized_types.merge(path.materialized_type_indices(direct.static_snapshots));
        for (auto const& snapshot : direct.static_snapshots)
        {
            auto const& local = routine.static_snapshots.at(snapshot);
            objects.snapshots.try_emplace(snapshot, llvm_object_info{
                .type = local.type,
                .alignment = local.minimum_alignment,
                .constant = true,
            });
        }
    };

    auto record_assembly = [&](type_symbol const& symbol, dependencies const& direct, call_site const* parent)
    {
        enqueue_references(symbol, direct, parent);
        for (auto const& [procedure, location] : direct.functanoids)
        {
            procedures.assembly_referenced_procedures.insert(procedure);
        }
    };

    if (early_init && stepped_output)
    {
        auto const& detectors = co_await rpnx::querygraph::request< llvm_attribute_detectors_query >(input.output_name);
        for (auto const& [attribute, detector] : detectors)
        {
            co_yield rpnx::querygraph::dependency< llvm_procedure_prefetch_query >(detector);
            enqueue_functanoid(builtin_symbol{.name = "DETECT_CPU_ARCHINFO"}, detector, std::nullopt, nullptr);
        }
    }
    auto const& target_code = co_await rpnx::querygraph::request< vm_procedure3_query >(entry_functanoid);
    auto const& target_dependencies = co_await rpnx::querygraph::request< direct_dependencies_query >({.symbol = entry.target_name, .set = dependency_set::native});
    if (entry.root_routine == llvm_backend::root_routine_emission::definition)
    {
        record_routine(entry.target_name, target_code, target_dependencies, nullptr);
    }
    else
    {
        vmir2::routine_dependency_path const path{target_code, dependency_set::native};
        type_roots.materialized_types = path.materialized_type_indices(target_dependencies.static_snapshots);
    }

    for (auto const* symbol : roots)
    {
        vmir2::functanoid_routine3 const* routine;
        if (symbol->type_is< instanciation_reference >())
        {
            routine = &(co_await rpnx::querygraph::request< vm_procedure3_query >(symbol->as< instanciation_reference >()));
        }
        else
        {
            routine = &(co_await rpnx::querygraph::request< unit_test_vmir_query >(*symbol));
        }
        auto const& direct = co_await rpnx::querygraph::request< direct_dependencies_query >({.symbol = *symbol, .set = dependency_set::native});
        record_routine(*symbol, *routine, direct, nullptr);
    }
    for (auto const& symbol : entry.runtime_asm_roots)
    {
        co_yield rpnx::querygraph::dependency< llvm_procedure_prefetch_query >(symbol);
        co_await rpnx::querygraph::request< asm_procedure_from_symbol_query >(symbol);
        auto const& direct = co_await rpnx::querygraph::request< direct_dependencies_query >({.symbol = symbol, .set = dependency_set::native});
        procedures.asm_functions.insert(symbol);
        record_assembly(symbol, direct, nullptr);
    }

    while (!pending_functanoids.empty() || !pending_runtime_procedures.empty() || !pending_antestatal_dependency_scans.empty() || !pending_struct_runtime_infos.empty())
    {
        while (!pending_struct_runtime_infos.empty())
        {
            type_symbol const& runtime_type = *pending_struct_runtime_infos.back();
            pending_struct_runtime_infos.pop_back();
            symbol_kind const runtime_symbol_kind = co_await rpnx::querygraph::request< symbol_type_query >(runtime_type);
            if (runtime_symbol_kind != symbol_kind::class_ || co_await rpnx::querygraph::request< class_type_query >(runtime_type) != class_kind::struct_)
            {
                continue;
            }
            struct_runtime_info const& runtime_info = co_await rpnx::querygraph::request< struct_runtime_info_query >(runtime_type);
            if (runtime_info.requirements.polymorphism == struct_polymorphism_kind::none)
            {
                continue;
            }
            type_roots.types.insert(runtime_type);
            type_roots.runtime_types.insert(runtime_type);
            type_roots.struct_phase_assignment_capacity = std::max(type_roots.struct_phase_assignment_capacity, runtime_info.subobjects.size());
            for (struct_phase_descriptor_group const& group : runtime_info.descriptor_groups)
            {
                for (std::vector< struct_phase_transition > const* transitions : {&group.field_transitions, &group.direct_base_transitions, &group.virtual_base_transitions})
                {
                    for (struct_phase_transition const& transition : *transitions)
                    {
                        type_roots.struct_phase_assignment_capacity = std::max(type_roots.struct_phase_assignment_capacity, transition.header_assignments.size());
                    }
                }
            }
            type_roots.materialized_types.insert(runtime_type);
            for (struct_runtime_subobject const& subobject : runtime_info.subobjects)
            {
                type_roots.materialized_types.insert(subobject.type);
                type_roots.types.insert(subobject.type);
            }
            for (struct_runtime_cast_record const& cast : runtime_info.cast_records)
            {
                type_roots.materialized_types.insert(cast.target_type);
            }
            for (struct_adjustment_thunk const& thunk : runtime_info.adjustment_thunks)
            {
                co_yield rpnx::querygraph::dependency< llvm_procedure_prefetch_query >(thunk.target_routine);
                enqueue_functanoid(runtime_type, thunk.target_routine, std::nullopt, nullptr);
            }
        }

        auto globals = std::exchange(pending_antestatal_dependency_scans, {});
        for (auto const* symbol : globals)
        {
            co_yield rpnx::querygraph::dependency< direct_dependencies_query >(direct_dependencies_input{.symbol = *symbol, .set = dependency_set::native});
        }
        for (auto position = globals.rbegin(); position != globals.rend(); ++position)
        {
            auto const& direct = co_await rpnx::querygraph::request< direct_dependencies_query >({.symbol = **position, .set = dependency_set::native});
            enqueue_references(**position, direct, nullptr);
        }

        for (auto const& reference : pending_runtime_procedures)
        {
            co_yield rpnx::querygraph::dependency< llvm_runtime_procedure_query >(reference.procedure);
        }
        for (auto const& reference : pending_runtime_procedures)
        {
            auto const& symbol = co_await rpnx::querygraph::request< llvm_runtime_procedure_query >(reference.procedure);
            co_yield rpnx::querygraph::dependency< llvm_procedure_prefetch_query >(symbol);
            procedures.runtime_procedures.emplace(reference, symbol);
            enqueue_functanoid(llvm_backend::runtime_procedure_initializee(reference.procedure), symbol, std::nullopt, nullptr);
        }
        pending_runtime_procedures.clear();

        auto round = std::exchange(pending_functanoids, {});
        std::reverse(round.begin(), round.end());

        std::vector< call_site const* > vm_requests;
        std::vector< type_symbol const* > callable_requests;
        vm_requests.reserve(round.size());
        for (auto const* site : round)
        {
            auto const& symbol = *site->symbol;
            auto const& instanciation = symbol.as< instanciation_reference >();
            auto const& declaration = instanciation.temploid.templexoid;
            auto const& symboid = co_await rpnx::querygraph::request< symboid_query >(declaration);
            if (symboid.type_is< ast2_asm_procedure_declaration >() || symboid.type_is< ast2_extern_procedure >())
            {
                co_yield rpnx::querygraph::dependency< asm_procedure_from_symbol_query >(symbol);
                callable_requests.push_back(&symbol);
                if (symboid.type_is< ast2_asm_procedure_declaration >() && procedures.asm_functions.insert(declaration).second)
                {
                    co_await rpnx::querygraph::request< asm_procedure_from_symbol_query >(declaration);
                    auto const& direct = co_await rpnx::querygraph::request< direct_dependencies_query >({.symbol = declaration, .set = dependency_set::native});
                    record_assembly(declaration, direct, site);
                }
                continue;
            }

            // Prefetch follows every direct call. The ordered walk only needs to collect the results.
            vm_requests.push_back(site);
        }

        for (auto const* symbol : callable_requests)
        {
            auto const& selected = co_await rpnx::querygraph::request< asm_procedure_from_symbol_query >(*symbol);
            if (!selected.callable_interface.has_value())
            {
                throw compiler_bug("Selected asm procedure has no callable interface: " + to_string(*symbol));
            }
            procedures.asm_callable_interfaces.insert(*symbol);
            for (auto const& argument : selected.callable_interface->args)
            {
                type_roots.types.insert(argument.type);
            }
            if (selected.callable_interface->return_type)
            {
                type_roots.types.insert(*selected.callable_interface->return_type);
            }
        }
        for (auto const* site : vm_requests)
        {
            vmir2::functanoid_routine3 const* routine;
            try
            {
                routine = &(co_await rpnx::querygraph::request< vm_procedure3_query >(site->symbol->as< instanciation_reference >()));
            }
            catch (compilation_error const& cause)
            {
                // A cached diagnostic may be shared by several component walks.
                auto error = cause;
                for (auto const* frame = site; frame; frame = frame->parent)
                {
                    auto const& caller = frame->caller_override ? *frame->caller_override : *frame->parent->symbol;
                    error.traceback.push_back(trace_frame{
                        .trace_context = "referenced from " + to_string(caller),
                        .location = frame->location,
                    });
                }
                throw error;
            }
            auto const& direct = co_await rpnx::querygraph::request< direct_dependencies_query >({.symbol = *site->symbol, .set = dependency_set::native});
            record_routine(*site->symbol, *routine, direct, site);
        }
    }

    // The worklist no longer refers to the visited set. Only VMIR procedures have inlinable definitions.
    for (auto const& symbol : procedures.asm_callable_interfaces)
    {
        procedures.inlinable_functions.erase(symbol);
    }
    co_yield rpnx::querygraph::subquery_result< llvm_component_object_roots >(std::monostate{}, std::move(objects));
    co_yield rpnx::querygraph::subquery_result< llvm_component_type_roots >(std::monostate{}, std::move(type_roots));
    co_return procedures;
}

rpnx::querygraph::coroutine< quxlang::llvm_component_imports_spec > quxlang::llvm_component_imports_impl(llvm_component_query_input const& input)
{
    auto const& procedures = co_await rpnx::querygraph::request< llvm_component_procedures_query >(input);
    std::map< type_symbol, llvm_procedure_import > imports;
    for (auto const& symbol : procedures.asm_callable_interfaces)
    {
        auto const& declaration = symbol.as< instanciation_reference >().temploid.templexoid;
        auto const& symboid = co_await rpnx::querygraph::request< symboid_query >(declaration);
        if (symboid.type_is< ast2_extern_procedure >())
        {
            auto const& external = symboid.get_as< ast2_extern_procedure >();
            imports.emplace(symbol, llvm_procedure_import{
                .name = external.external_symbol_name,
                .library = external.external_scope_name,
                .version = external.version,
                .optional = external.is_optional,
            });
        }
    }
    co_return imports;
}
