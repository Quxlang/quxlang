// Copyright 2024-2026 Ryan P. Nicholl, rnicholl@protonmail.com
#include <quxlang/queries/output_binaries_check.hpp>
#include <quxlang/queries/run_static_tests.hpp>
#include <quxlang/queries/test_execution_status.hpp>
#include <quxlang/queries/llvm_compilation_unit_identities.hpp>
#include <quxlang/queries/llvm_post_codegen.hpp>
#include <quxlang/queries/llvm_postoptimize.hpp>
#include <quxlang/queries/llvm_preoptimize.hpp>
#include <quxlang/queries/llvm_component_entry.hpp>

#include "quxlang/blake2b.hpp"
#include "quxlang/compiler_querygraph.hpp"
#include "quxlang/data/contextual_type_reference.hpp"
#include "quxlang/llvm-backend.hpp"
#include "quxlang/manipulators/mangler.hpp"
#include "quxlang/manipulators/typeutils.hpp"
#include "quxlang/queries/asm_procedure_from_symbol.hpp"
#include "quxlang/queries/functanoid_return_type.hpp"
#include "quxlang/queries/global_is_antestatal_static.hpp"
#include "quxlang/queries/instanciation.hpp"
#include "quxlang/queries/list_static_tests.hpp"
#include "quxlang/queries/list_unit_tests.hpp"
#include "quxlang/queries/lookup.hpp"
#include "quxlang/queries/output_binaries_information.hpp"
#include "quxlang/queries/output_binary_artifacts.hpp"
#include "quxlang/queries/output_cortado_input.hpp"
#include "quxlang/queries/output_llvm_input.hpp"
#include "quxlang/queries/static_test_vmir.hpp"
#include "quxlang/queries/symboid.hpp"
#include "quxlang/queries/symbol_type.hpp"
#include "quxlang/queries/temploid_formal_ensig.hpp"
#include "quxlang/queries/uintpointer_type.hpp"
#include "quxlang/queries/unit_test_vmir.hpp"
#include "quxlang/queries/vm_procedure3.hpp"
#include "quxlang/queries/vmir_dependencies.hpp"
#include "quxlang/source_loader.hpp"
#include "quxlang/vmir2/assembler.hpp"
#include "quxlang/vmir2/routine_requirements.hpp"
#include "quxlang/vmir2/source_index.hpp"
#include "qxc_internal.hpp"
#include "qxc_output_paths.hpp"
#include <quxlang/ast2/ast2_entity.hpp>
#include <quxlang/data/compilation_result.hpp>

#include <llvm/Support/Threading.h>
#include <rpnx/serialization4.hpp>

#if defined(__clang__)
#if __has_feature(address_sanitizer)
#define QUXLANG_QXC_ADDRESS_SANITIZER
#endif
#elif defined(__SANITIZE_ADDRESS__)
#define QUXLANG_QXC_ADDRESS_SANITIZER
#endif

// ASan supplies its own C++ allocation operators for heap tracking.
#if !defined(QUXLANG_QXC_ADDRESS_SANITIZER)
#include <mimalloc-new-delete.h>
#endif

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace quxlang::qxc_detail
{
class qxc_implementation
{
  public:
    /** Reports compile-time test outcomes and the reason for each conditional skip. */
    void print_static_test_results(quxlang::static_test_results const& results)
    {
        for (std::pair< std::string const, std::string > const& skipped : results.skipped)
        {
            std::cout << "SKIPPED: " << skipped.first << " - " << skipped.second << '\n';
        }
        std::cout << results.passed << " static tests passed, " << results.skipped.size() << " skipped, "
                  << results.known_broken << " known broken, " << results.known_failing << " known failing" << std::endl;
    }

    /** Returns a deterministic BLAKE2b-512 digest of the loaded source bundle. */
    auto source_bundle_hash(quxlang::source_bundle const& bundle) -> std::string
    {
        std::vector< std::byte > serialized;
        rpnx::serial4::serialize_iter(bundle, std::back_inserter(serialized));
        return quxlang::blake2b::hex(serialized);
    }

    /**
     * Builds the same source file index as source_file_index_query, without
     * requiring a querygraph request during qxc diagnostic setup.
     */
    auto make_source_file_index(quxlang::source_bundle const& bundle) -> quxlang::source_file_index
    {
        quxlang::source_file_index result;
        std::uint64_t next_id = 0;

        for (auto const& [source_module, module] : bundle.module_sources)
        {
            for (auto const& [relative_path, file] : module.files)
            {
                (void)file;
                quxlang::source_file_name name{.source_module = source_module, .relative_path = relative_path};
                result.id_to_file.emplace(next_id, name);
                result.file_to_id.emplace(std::move(name), next_id);
                ++next_id;
            }
        }

        return result;
    }

    /** Select the pool size from the CPUs available to this process. */
    static auto default_worker_count() -> std::optional< std::size_t >
    {
        if constexpr (!llvm::llvm_is_multithreaded())
        {
            return std::nullopt;
        }
        // Logical siblings improve throughput on smaller hosts. On large hosts the
        // extra threads contend for the same cores and shared query caches.
        constexpr unsigned logical_worker_limit = 64;
        unsigned const available = llvm::hardware_concurrency().compute_thread_count();
        if (available <= logical_worker_limit)
        {
            return available;
        }
        int const physical = llvm::get_physical_cores();
        if (physical <= 0)
        {
            return available;
        }
        return std::clamp(static_cast< unsigned >(physical), logical_worker_limit, available);
    }

    /** The scheduler can evaluate root requests from several target graphs concurrently.
     * The driver consumes their results and publishes artifacts in configured target order.
     */
    struct target_requests
    {
        std::optional< quxlang::compiler_querygraph > graph;
        std::future< bool > check;
        std::future< quxlang::output_binary_artifacts_query::output_type > artifacts;
        std::future< quxlang::static_test_results > static_tests;
        std::exception_ptr submission_error;

        /** Enables concurrent destruction of independent compiler caches when supported by QueryGraph. */
        template < typename Options = rpnx::querygraph::graph::options >
        static auto graph_options(bool debug_timing) -> Options
        {
            Options options{.enable_timing = debug_timing};
            if constexpr (requires { options.parallel_cache_cleanup; })
            {
                options.parallel_cache_cleanup = true;
            }
            return options;
        }

        target_requests(rpnx::querygraph::scheduler& scheduler, rpnx::cow< quxlang::source_bundle > const& bundle,
                        std::string const& name, quxlang::target_configuration const& config, bool check_only, bool debug_timing)
        {
            try
            {
                graph.emplace(scheduler, bundle, name, config.target_output_config, std::nullopt, graph_options(debug_timing));
                if (check_only)
                {
                    check = graph->raw_graph().async_make_request< quxlang::output_binaries_check_query >(std::monostate{});
                }
                else
                {
                    artifacts = graph->raw_graph().async_make_request< quxlang::output_binary_artifacts_query >(std::monostate{});
                }
                if (config.run_static_tests)
                {
                    static_tests = graph->raw_graph().async_make_request< quxlang::run_static_tests_query >(std::monostate{});
                }
            }
            catch (quxlang::compilation_error const&)
            {
                submission_error = std::current_exception();
            }
        }
    };

    /**
     * A later target can finish before the next target to publish. Its futures own
     * the completed results, so the driver can release its graph and reuse the slot.
     */
    template < typename Scheduler >
    static bool release_completed_target(Scheduler& scheduler, std::deque< target_requests >& pending)
    {
        using graph = rpnx::querygraph::graph;
        if constexpr (requires(std::vector< graph* > graphs) { scheduler.wait_for_any_idle(graphs); })
        {
            if (!pending.front().graph || pending.front().submission_error)
            {
                return false;
            }
            std::vector< graph* > active;
            for (target_requests& target : pending)
            {
                if (target.graph)
                {
                    active.push_back(&target.graph->raw_graph());
                }
            }
            graph& finished = scheduler.wait_for_any_idle(active);
            if (&finished == active.front())
            {
                return false;
            }
            for (target_requests& target : pending)
            {
                if (target.graph && &target.graph->raw_graph() == &finished)
                {
                    target.graph.reset();
                    return true;
                }
            }
        }
        return false;
    }

    /**
     * Converts a referenced routine symbol into the concrete functanoid qxc can emit.
     */
    auto concrete_functanoid_from_symbol(quxlang::compiler_querygraph& graph, quxlang::type_symbol const& symbol) -> std::optional< quxlang::instanciation_reference >
    {
            return rpnx::apply_visitor< std::optional< quxlang::instanciation_reference > >(symbol,
            [&](auto const& selected_symbol) -> std::optional< quxlang::instanciation_reference >
            {
                using selected_symbol_type = std::decay_t< decltype(selected_symbol) >;

                if constexpr (std::is_same_v< selected_symbol_type, quxlang::instanciation_reference >)
                {
                    return selected_symbol;
                }
                else if constexpr (std::is_same_v< selected_symbol_type, quxlang::temploid_reference >)
                {
                    std::optional< quxlang::temploid_ensig > formal_ensig = graph.make_request< quxlang::temploid_formal_ensig_query >(selected_symbol);
                    if (!formal_ensig.has_value())
                    {
                        throw quxlang::semantic_compilation_error("Cannot resolve selected overload for procedure pointer target: " + quxlang::to_string(symbol));
                    }

                    if (overload_has_unspecialized_parameters(*formal_ensig))
                    {
                        throw quxlang::semantic_compilation_error("Cannot emit uninstantiated procedure pointer target: " + quxlang::to_string(symbol));
                    }

                    return quxlang::instanciation_reference{
                        .temploid = selected_symbol,
                        .params = instantiate_declared_overload(*formal_ensig),
                    };
                }
                else
                {
                    return std::nullopt;
                }
            });
    }

    using functanoid_reference_locations = std::map< quxlang::type_symbol, std::optional< quxlang::source_location > >;
        using runtime_procedure_reference_locations = std::map< quxlang::llvm_backend::runtime_procedure_reference, std::optional< quxlang::source_location > >;

    void validate_executable_entry_signature(quxlang::compiler_querygraph& graph, quxlang::instanciation_reference const& entry_functanoid)
    {
        if (!entry_functanoid.params.positional.empty() || !entry_functanoid.params.named.empty())
        {
            throw quxlang::semantic_compilation_error("Executable entry functanoid must have signature PROCEDURE(: I32): " + quxlang::to_string(entry_functanoid));
        }

        quxlang::type_symbol const return_type = graph.make_request< quxlang::functanoid_return_type_query >(entry_functanoid);
        if (return_type != quxlang::type_symbol(quxlang::int_type{.bits = 32, .has_sign = true}))
        {
            throw quxlang::semantic_compilation_error("Executable entry functanoid must have signature PROCEDURE(: I32): " + quxlang::to_string(entry_functanoid));
        }
    }

    /**
     * Records a concrete functanoid dependency and the source location that referenced it.
     */
    void record_referenced_functanoid(quxlang::compiler_querygraph& graph, functanoid_reference_locations& result, quxlang::type_symbol const& symbol, std::optional< quxlang::source_location > location)
    {
        std::optional< quxlang::instanciation_reference > concrete = concrete_functanoid_from_symbol(graph, symbol);
        if (!concrete.has_value() && symbol.type_is< quxlang::initialization_reference >())
        {
            concrete = graph.make_request< quxlang::instanciation_query >(symbol.get_as< quxlang::initialization_reference >());
        }
        if (!concrete.has_value())
        {
            throw quxlang::compiler_bug("VMIR2 routine references a non-functanoid symbol: " + quxlang::to_string(symbol));
        }

        quxlang::type_symbol concrete_symbol = *concrete;
        std::pair< functanoid_reference_locations::iterator, bool > insertion = result.emplace(concrete_symbol, location);
        if (!insertion.second && !insertion.first->second.has_value() && location.has_value())
        {
            insertion.first->second = location;
        }
    }

    /**
     * Records an abstract runtime procedure dependency and the source location that required it.
     */
        void record_referenced_runtime_procedure(runtime_procedure_reference_locations& result, quxlang::llvm_backend::runtime_procedure_reference const& reference, std::optional< quxlang::source_location > location)
    {
        std::pair< runtime_procedure_reference_locations::iterator, bool > insertion = result.emplace(reference, location);
        if (!insertion.second && !insertion.first->second.has_value() && location.has_value())
        {
            insertion.first->second = location;
        }
    }

    /**
     * Finds direct functanoid dependencies in the selected execution mode and retains source locations.
     */
    auto directly_referenced_functanoid_locations(quxlang::compiler_querygraph& graph, quxlang::type_symbol const& symbol, quxlang::dependency_set dependency_mode) -> functanoid_reference_locations
    {
        functanoid_reference_locations result;
            quxlang::dependencies const& dependencies = graph.make_request< quxlang::direct_dependencies_query >(quxlang::direct_dependencies_input{.symbol = symbol, .set = dependency_mode});
        for (auto const& [symbol, location] : dependencies.functanoids)
        {
            record_referenced_functanoid(graph, result, symbol, location);
        }

        return result;
    }

    /**
     * Finds abstract runtime procedures required in the selected execution mode.
     */
    auto directly_referenced_runtime_procedure_locations(quxlang::compiler_querygraph& graph, quxlang::type_symbol const& symbol, quxlang::dependency_set dependency_mode) -> runtime_procedure_reference_locations
    {
        runtime_procedure_reference_locations result;
            quxlang::dependencies const& dependencies = graph.make_request< quxlang::direct_dependencies_query >(quxlang::direct_dependencies_input{.symbol = symbol, .set = dependency_mode});
        for (quxlang::vmir_runtime_dependency const dependency : dependencies.runtime_dependencies)
        {
            quxlang::llvm_backend::runtime_procedure procedure = quxlang::llvm_backend::runtime_procedure_from_dependency(dependency);
            record_referenced_runtime_procedure(result, quxlang::llvm_backend::runtime_procedure_reference{.procedure = procedure}, std::nullopt);
        }

        return result;
    }

    /**
     * Builds the traceback carried from a caller routine to one directly referenced dependency.
     */
        auto make_dependency_traceback(std::vector< quxlang::trace_frame > const& caller_traceback, quxlang::type_symbol const& caller, std::optional< quxlang::source_location > location) -> std::vector< quxlang::trace_frame >
    {
        std::vector< quxlang::trace_frame > result;
        result.push_back(quxlang::trace_frame{
            .trace_context = "referenced from " + quxlang::to_string(caller),
            .location = location,
        });
        result.insert(result.end(), caller_traceback.begin(), caller_traceback.end());
        return result;
    }

    /**
     * Resolves the configured output entry point to a concrete functanoid.
     */
        auto resolve_entry_functanoid(quxlang::compiler_querygraph& graph, std::string const& module_name, quxlang::type_symbol const& main_functanoid) -> quxlang::instanciation_reference
    {
        quxlang::type_symbol const module_context = quxlang::absolute_module_reference{.module_name = module_name};
        quxlang::type_symbol contextual_entry = quxlang::with_context(main_functanoid, module_context);

        auto resolved_entry = graph.make_request< quxlang::lookup_query >(quxlang::contextual_type_reference{
            .context = module_context,
            .type = contextual_entry,
        });

        if (!resolved_entry.has_value())
        {
            throw quxlang::semantic_compilation_error("Could not resolve main functanoid '" + quxlang::to_string(main_functanoid) + "' in module '" + module_name + "'");
        }

        if (auto concrete = concrete_functanoid_from_symbol(graph, *resolved_entry); concrete.has_value())
        {
            return *concrete;
        }

        quxlang::initialization_reference empty_call;
        if (resolved_entry->type_is< quxlang::initialization_reference >())
        {
            empty_call = resolved_entry->as< quxlang::initialization_reference >();
        }
        else
        {
            empty_call.initializee = *resolved_entry;
        }

        empty_call.lookup_kind = quxlang::function_lookup_kind::invocation;
        auto instanciation = graph.make_request< quxlang::instanciation_query >(std::move(empty_call));
        if (!instanciation.has_value())
        {
            throw quxlang::semantic_compilation_error("Main functanoid '" + quxlang::to_string(main_functanoid) + "' in module '" + module_name + "' is not callable as a concrete function");
        }

        return *instanciation;
    }

    /**
     * Finds the optional runtime-provided Linux process entrypoint declaration for one target.
     */
        auto try_resolve_runtime_entrypoint(quxlang::compiler_querygraph& graph, quxlang::target_configuration const& target_config, std::string const& entrypoint_name) -> std::optional< quxlang::type_symbol >
    {
        if (!target_config.module_configurations.contains("RUNTIME"))
        {
            return std::nullopt;
        }

        quxlang::type_symbol runtime_start = quxlang::subsymbol{
            .of = quxlang::absolute_module_reference{.module_name = "RUNTIME"},
            .name = entrypoint_name,
        };
        quxlang::ast2_symboid const symboid = graph.make_request< quxlang::symboid_query >(runtime_start);
        if (symboid.type_is< std::monostate >())
        {
            return std::nullopt;
        }
        if (!symboid.type_is< quxlang::ast2_asm_procedure_declaration >())
        {
            throw quxlang::semantic_compilation_error("RUNTIME_MODULE::" + entrypoint_name + " must be an ASM_PROCEDURE");
        }

        return runtime_start;
    }

    /**
     * Resolves one abstract runtime procedure role to the concrete functanoid initialized for a target.
     */
        auto resolve_runtime_procedure_symbol(quxlang::compiler_querygraph& graph, quxlang::target_configuration const& target_config, quxlang::llvm_backend::runtime_procedure_reference const& reference) -> quxlang::type_symbol
    {
        if (!target_config.module_configurations.contains("RUNTIME"))
        {
            if (reference.procedure == quxlang::llvm_backend::runtime_procedure::panic)
            {
                throw quxlang::semantic_compilation_error("Native PANIC lowering requires MODULE(RUNTIME)::PANIC");
            }
            throw quxlang::semantic_compilation_error("Native ASSERT lowering requires MODULE(RUNTIME)::ASSERT_FAIL");
        }

        quxlang::type_symbol uintpointer_type = graph.make_request< quxlang::uintpointer_type_query >(std::monostate{});
        quxlang::initialization_reference runtime_init = quxlang::llvm_backend::runtime_procedure_initialization(reference.procedure, uintpointer_type);
        std::optional< quxlang::type_symbol > runtime_lookup = graph.make_request< quxlang::lookup_query >(quxlang::contextual_type_reference{
            .context = quxlang::absolute_module_reference{.module_name = "RUNTIME"},
            .type = std::move(runtime_init),
        });

        if (!runtime_lookup.has_value())
        {
            if (reference.procedure == quxlang::llvm_backend::runtime_procedure::panic)
            {
                throw quxlang::semantic_compilation_error("Native PANIC lowering requires MODULE(RUNTIME)::PANIC");
            }
            throw quxlang::semantic_compilation_error("Could not resolve runtime procedure: " + quxlang::to_string(quxlang::llvm_backend::runtime_procedure_initializee(reference.procedure)));
        }
        if (runtime_lookup->type_is< quxlang::instanciation_reference >())
        {
            return *runtime_lookup;
        }
        if (!runtime_lookup->type_is< quxlang::initialization_reference >())
        {
            if (reference.procedure == quxlang::llvm_backend::runtime_procedure::panic)
            {
                throw quxlang::semantic_compilation_error("Native PANIC lowering requires MODULE(RUNTIME)::PANIC");
            }
            throw quxlang::semantic_compilation_error("Runtime procedure did not resolve to an initialization reference: " + quxlang::to_string(quxlang::llvm_backend::runtime_procedure_initializee(reference.procedure)));
        }

            std::optional< quxlang::instanciation_reference > runtime_instanciation = graph.make_request< quxlang::instanciation_query >(runtime_lookup->as< quxlang::initialization_reference >());
        if (!runtime_instanciation.has_value())
        {
            if (reference.procedure == quxlang::llvm_backend::runtime_procedure::panic)
            {
                throw quxlang::semantic_compilation_error("Native PANIC lowering requires MODULE(RUNTIME)::PANIC");
            }
            throw quxlang::semantic_compilation_error("Could not initialize runtime procedure: " + quxlang::to_string(quxlang::llvm_backend::runtime_procedure_initializee(reference.procedure)));
        }

        return *runtime_instanciation;
    }

    /**
     * Writes one VMIR2 routine text file for qxc output.
     */
    auto write_vmir2_text_file(std::filesystem::path const& build_dir, quxlang::type_symbol const& functanoid_symbol, std::string const& ir_text) -> std::filesystem::path
    {
        std::filesystem::path const ir_path = quxlang::qxc_detail::make_vmir2_output_path(build_dir, quxlang::mangle(functanoid_symbol));
        std::filesystem::create_directories(ir_path.parent_path());

        std::ofstream outfile(ir_path, std::ios::binary | std::ios::trunc);
        if (!outfile)
        {
            throw quxlang::compilation_error("Failed to open VMIR2 output file: " + ir_path.string());
        }

        outfile.write(ir_text.data(), static_cast< std::streamsize >(ir_text.size()));
        if (!outfile)
        {
            throw quxlang::compilation_error("Failed to write VMIR2 output file: " + ir_path.string());
        }

        return ir_path;
    }

    /**
     * Writes one independently compiled input LLVM component for qxc output.
     */
        auto write_output_module_input_llvm_text_file(std::filesystem::path const& build_dir, std::string const& output_name, quxlang::type_symbol const& entry_symbol, std::string const& ir_text) -> std::filesystem::path
    {
        std::filesystem::path const ir_path = quxlang::qxc_detail::make_output_module_input_llvm_output_path(build_dir, output_name);
        std::filesystem::create_directories(ir_path.parent_path());
            std::string const header_comment = "; Quxlang output module: " + output_name +
                                               "\n"
                                               "; Quxlang entry: " +
                                               quxlang::to_string(entry_symbol) + "\n\n";

        std::ofstream outfile(ir_path, std::ios::binary | std::ios::trunc);
        if (!outfile)
        {
            throw quxlang::compilation_error("Failed to open output-module LLVM file: " + ir_path.string());
        }

        outfile.write(header_comment.data(), static_cast< std::streamsize >(header_comment.size()));
        outfile.write(ir_text.data(), static_cast< std::streamsize >(ir_text.size()));
        if (!outfile)
        {
            throw quxlang::compilation_error("Failed to write output-module LLVM file: " + ir_path.string());
        }

        return ir_path;
    }

    /**
     * Writes one independently compiled final LLVM component for qxc output.
     */
        auto write_output_module_final_llvm_text_file(std::filesystem::path const& build_dir, std::string const& output_name, quxlang::type_symbol const& entry_symbol, std::string const& ir_text) -> std::filesystem::path
    {
        std::filesystem::path const ir_path = quxlang::qxc_detail::make_output_module_final_llvm_output_path(build_dir, output_name);
        std::filesystem::create_directories(ir_path.parent_path());
            std::string const header_comment = "; Quxlang output module: " + output_name +
                                               "\n"
                                               "; Quxlang entry: " +
                                               quxlang::to_string(entry_symbol) + "\n\n";

        std::ofstream outfile(ir_path, std::ios::binary | std::ios::trunc);
        if (!outfile)
        {
            throw quxlang::compilation_error("Failed to open final output-module LLVM file: " + ir_path.string());
        }

        outfile.write(header_comment.data(), static_cast< std::streamsize >(header_comment.size()));
        outfile.write(ir_text.data(), static_cast< std::streamsize >(ir_text.size()));
        if (!outfile)
        {
            throw quxlang::compilation_error("Failed to write final output-module LLVM file: " + ir_path.string());
        }

        return ir_path;
    }

    /**
     * Writes one final qxc output artifact using the configured output name directly.
     */
        auto write_final_output_file(std::filesystem::path const& output_dir, std::string const& output_name, quxlang::machine_target_info const& machine, std::vector< std::byte > const& file_bytes) -> std::filesystem::path
    {
        std::filesystem::path const executable_path = output_dir / output_name;
        std::filesystem::create_directories(executable_path.parent_path());

        std::ofstream outfile(executable_path, std::ios::binary | std::ios::trunc);
        if (!outfile)
        {
            throw quxlang::compilation_error("Failed to open output executable file: " + executable_path.string());
        }

        outfile.write(reinterpret_cast< char const* >(file_bytes.data()), static_cast< std::streamsize >(file_bytes.size()));
        if (!outfile)
        {
            throw quxlang::compilation_error("Failed to write output executable file: " + executable_path.string());
        }

            std::filesystem::perms permissions = std::filesystem::perms::owner_read | std::filesystem::perms::owner_write | std::filesystem::perms::group_read | std::filesystem::perms::others_read;
            if (machine.cpu_type != quxlang::cpu::jvm)
            {
                permissions |= std::filesystem::perms::owner_exec | std::filesystem::perms::group_exec | std::filesystem::perms::others_exec;
            }
            std::filesystem::permissions(executable_path, permissions, std::filesystem::perm_options::replace);

        return executable_path;
    }

    /**
     * Writes one independently compiled final object file for qxc output.
     */
        auto write_output_module_final_object_file(std::filesystem::path const& build_dir, std::string const& output_name, std::vector< std::byte > const& object_bytes) -> std::filesystem::path
    {
        std::filesystem::path const object_path = quxlang::qxc_detail::make_output_module_final_object_output_path(build_dir, output_name);
        std::filesystem::create_directories(object_path.parent_path());

        std::ofstream outfile(object_path, std::ios::binary | std::ios::trunc);
        if (!outfile)
        {
            throw quxlang::compilation_error("Failed to open final output-module LLVM object file: " + object_path.string());
        }

        outfile.write(reinterpret_cast< char const* >(object_bytes.data()), static_cast< std::streamsize >(object_bytes.size()));
        if (!outfile)
        {
            throw quxlang::compilation_error("Failed to write final output-module LLVM object file: " + object_path.string());
        }

        return object_path;
    }

    /**
     * VMIR2 routines reachable from one diagnostic root.
     */
    struct collected_routine_tree
    {
        std::map< quxlang::type_symbol, quxlang::vmir2::functanoid_routine3 > routines;
    };

    /**
     * Formats a traceback location using source-bundle-relative paths and only the start position.
     */
    auto format_traceback_location(quxlang::vmir2::source_index const* source_index, std::optional< quxlang::source_location > const& location) -> std::string
    {
        if (!location.has_value())
        {
            return {};
        }

        if (source_index != nullptr)
        {
            std::map< std::uint64_t, quxlang::vmir2::indexed_source_file >::const_iterator file_iter = source_index->files.find(location->file_id);
            if (file_iter != source_index->files.end())
            {
                quxlang::vmir2::source_position const begin = file_iter->second.position(location->begin_index);
                return file_iter->second.path() + ":" + std::to_string(begin.line) + ":" + std::to_string(begin.column);
            }
        }

        quxlang::source_location start_location = *location;
        start_location.end_index.reset();
        std::string formatted;
        formatted = quxlang::source_location_suffix(start_location);

        static std::string const source_prefix = " @@ ";
        if (formatted.starts_with(source_prefix))
        {
            formatted.erase(0, source_prefix.size());
        }
        else if (formatted.starts_with(' '))
        {
            formatted.erase(0, 1);
        }

        return formatted;
    }

    /**
     * Prints a qxc compilation error with the active target and source traceback captured by the compiler.
     */
        void print_compilation_error(std::ostream& output, quxlang::compilation_error const& error, quxlang::vmir2::source_index const* source_index, std::optional< std::string > const& target_name)
    {
        output << "qxc: compilation error";
        if (target_name.has_value())
        {
            output << " in target '" << *target_name << "'";
        }
        output << ": " << error.what() << '\n';
        if (error.traceback.empty())
        {
            return;
        }

        output << "backtrace:\n";
        for (std::size_t i = 0; i < error.traceback.size(); ++i)
        {
            quxlang::trace_frame const& frame = error.traceback.at(i);
            std::string const location = format_traceback_location(source_index, frame.location);

            output << "  #" << i;
            if (!location.empty())
            {
                output << " " << location;
            }
            else
            {
                output << " <unknown source>";
            }

            if (!frame.trace_context.empty())
            {
                output << " in " << frame.trace_context;
            }
            output << '\n';
        }
    }
    int run(int argc, char** argv)
{
    rpnx::cow< quxlang::vmir2::source_index > source_index = nullptr;
    std::optional< std::string > active_target_name;

    try
    {
        bool verbose = true;
        static constexpr std::string_view usage =
            "Usage: qxc build <input directory> <output directory> [--debug-compile-output] [--debug-timing] [--workers N] [--max-concurrent-compiler-graphs N] [target,...]\n"
            "       qxc check <input directory> [--debug-timing] [--workers N] [--max-concurrent-compiler-graphs N] [target,...]";
        if (argc < 2)
        {
            throw quxlang::compilation_error(std::string(usage));
        }
        std::string_view const command(argv[1]);
        if (command != "build" && command != "check")
        {
            throw quxlang::compilation_error("Unknown command: " + std::string(command) + "\n" + std::string(usage));
        }
        // The check command evaluates the frontend of every configured output and writes no files.
        bool const check_only = command == "check";
        int const first_option_index = check_only ? 3 : 4;
        if (argc < first_option_index)
        {
            throw quxlang::compilation_error(std::string(usage));
        }

        std::filesystem::path input = argv[2];
        std::filesystem::path output;
        if (!check_only)
        {
            output = argv[3];
        }
        bool debug_compile_output = false;
        std::size_t max_concurrent_compiler_graphs = 1;
        rpnx::querygraph::scheduler::options scheduler_options;

        bool debug_timing = false;
        std::optional< std::set< std::string > > configured_targets;
        for (std::size_t argument_index = static_cast< std::size_t >(first_option_index); argument_index < static_cast< std::size_t >(argc); ++argument_index)
        {
            std::string_view argument(argv[argument_index]);
            constexpr std::string_view graph_option = "--max-concurrent-compiler-graphs";
            constexpr std::string_view worker_option = "--workers";
            auto const option = argument.substr(0, argument.find('='));
            if (option == graph_option || option == worker_option)
            {
                if (argument == option)
                {
                    if (++argument_index == static_cast< std::size_t >(argc))
                    {
                        throw quxlang::compilation_error("Missing value for " + std::string(option));
                    }
                    argument = argv[argument_index];
                }
                else
                {
                    argument.remove_prefix(option.size() + 1);
                }
                std::size_t count = 0;
                auto const end = argument.data() + argument.size();
                auto const result = std::from_chars(argument.data(), end, count);
                if (result.ec != std::errc{} || result.ptr != end || count == 0)
                {
                    throw quxlang::compilation_error(std::string(option) + " requires a positive integer");
                }
                if (option == worker_option)
                {
                    scheduler_options.thread_count = count;
                }
                else
                {
                    max_concurrent_compiler_graphs = count;
                }
                continue;
            }
            if (argument == "--debug-compile-output" && !check_only)
            {
                debug_compile_output = true;
                continue;
            }
            if (argument == "--debug-timing")
            {
                debug_timing = true;
                continue;
            }
            if (argument.empty() || argument.starts_with('-'))
            {
                throw quxlang::compilation_error("Invalid target selection: " + std::string(argument));
            }
            if (!configured_targets.has_value())
            {
                configured_targets.emplace();
            }
            std::size_t start = 0;
            while (start <= argument.size())
            {
                std::size_t end = argument.find(',', start);
                if (end == std::string_view::npos)
                {
                    end = argument.size();
                }
                if (end == start)
                {
                    throw quxlang::compilation_error("Target selection contains an empty name");
                }
                configured_targets->emplace(argument.substr(start, end - start));
                start = end + 1;
            }
        }
        rpnx::cow< quxlang::source_bundle > input_srcs(quxlang::load_bundle_sources_for_targets(input, configured_targets));
        std::cout << "Source bundle BLAKE2b-512: " << source_bundle_hash(*input_srcs) << std::endl;
        source_index = rpnx::cow< quxlang::vmir2::source_index >(make_source_file_index(*input_srcs), *input_srcs);

        if (!scheduler_options.thread_count)
        {
            scheduler_options.thread_count = default_worker_count();
        }
        rpnx::querygraph::scheduler scheduler(scheduler_options);
        bool any_failure = false;
        std::deque< target_requests > pending;
        std::size_t active_graphs = 0;
        auto next = input_srcs->targets.cbegin();
        for (auto current = next; current != input_srcs->targets.cend(); ++current, pending.pop_front())
        {
            while (next != input_srcs->targets.cend())
            {
                if (active_graphs == max_concurrent_compiler_graphs)
                {
                    // Debug output can request additional queries after the artifact is written.
                    if (active_graphs == 1 || debug_compile_output || !release_completed_target(scheduler, pending))
                    {
                        break;
                    }
                    --active_graphs;
                }
                auto& submitted = pending.emplace_back(scheduler, input_srcs, next->first, next->second, check_only, debug_timing);
                if (submitted.graph)
                {
                    ++active_graphs;
                }
                ++next;
            }

            auto const& [target_name, target_config] = *current;
            target_requests& requests = pending.front();
            if (requests.graph)
            {
                --active_graphs;
            }
            active_target_name = target_name;
            try
            {
                if (verbose)
                {
                    if constexpr (QUXLANG_DEBUG_MESSAGES_ENABLED)
                    {
                        std::cout << "Compiling Target: " << target_name << std::endl;
                    }
                }

                if (requests.submission_error)
                {
                    std::rethrow_exception(requests.submission_error);
                }
                if (check_only)
                {
                    (void)requests.check.get();
                    if (requests.static_tests.valid())
                    {
                        print_static_test_results(requests.static_tests.get());
                    }
                    std::cout << "Checked target: " << target_name << std::endl;
                    active_target_name.reset();
                    continue;
                }

                std::filesystem::path const build_dir = output / "build" / target_name;
                std::filesystem::path const output_dir = output / "output";

                std::filesystem::create_directories(output_dir);
                try
                {
                    auto artifacts = requests.artifacts.get();
                    if (requests.static_tests.valid())
                    {
                        print_static_test_results(requests.static_tests.get());
                    }

                    for (auto const& [name, artifact] : artifacts)
                    {
                        auto const& bytes = artifact.get();
                        std::filesystem::path const executable_path = write_final_output_file(output_dir, name, target_config.target_output_config, bytes);
                        std::cout << "Output binary BLAKE2b-512 (" << name << "): " << quxlang::blake2b::hex(bytes) << std::endl;
                        if (verbose)
                        {
                            std::cout << "Wrote output executable: " << name << " -> " << executable_path.string() << std::endl;
                        }
                    }
                }
                catch (quxlang::compilation_error const& error)
                {
                    print_compilation_error(std::cerr, error, source_index.has_value() ? &*source_index : nullptr, active_target_name);
                    any_failure = true;
                }

                if (!debug_compile_output)
                {
                    active_target_name.reset();
                    continue;
                }

                quxlang::compiler_querygraph& graph = *requests.graph;
                std::filesystem::create_directories(output_dir);

                        std::map< std::string, quxlang::output_query_output > const outputs_to_compile = graph.make_request< quxlang::output_binaries_information_query >(std::monostate{});
                std::set< quxlang::type_symbol > compiled_vmir2_routines;
                        auto collect_routine_tree = [&](quxlang::type_symbol root_symbol, quxlang::vmir2::functanoid_routine3 const& root_routine, std::vector< quxlang::trace_frame > root_traceback, std::optional< quxlang::type_symbol > runtime_program_start, quxlang::dependency_set dependency_mode) -> collected_routine_tree
                {
                    std::vector< std::pair< quxlang::instanciation_reference, std::vector< quxlang::trace_frame > > > pending_functanoids;
                    std::set< quxlang::type_symbol > queued_functanoids;
                    std::map< quxlang::type_symbol, quxlang::vmir2::functanoid_routine3 > tree_routines;
                    std::map< quxlang::type_symbol, quxlang::asm_callable > asm_callable_interfaces;
                    std::map< quxlang::type_symbol, quxlang::asm_procedure > asm_routines;
                    std::map< quxlang::llvm_backend::runtime_procedure_reference, quxlang::type_symbol > runtime_procedures;
                    std::set< quxlang::type_symbol > queued_antestatal_globals;
                    std::vector< quxlang::type_symbol > pending_antestatal_globals;
                    tree_routines.emplace(root_symbol, root_routine);

                    struct pending_runtime_procedure_entry
                    {
                        quxlang::llvm_backend::runtime_procedure_reference reference;
                        std::vector< quxlang::trace_frame > traceback;
                    };

                    auto enqueue_functanoid = [&](quxlang::instanciation_reference const& functanoid, std::vector< quxlang::trace_frame > traceback) -> void
                    {
                        quxlang::type_symbol functanoid_symbol = functanoid;
                        if (!queued_functanoids.insert(functanoid_symbol).second)
                        {
                            return;
                        }
                        pending_functanoids.push_back(std::make_pair(functanoid, std::move(traceback)));
                    };
                    auto enqueue_antestatal_global = [&](quxlang::type_symbol const& symbol) -> void
                    {
                        if (queued_antestatal_globals.insert(symbol).second)
                        {
                            pending_antestatal_globals.push_back(symbol);
                        }
                    };
                    std::vector< pending_runtime_procedure_entry > pending_runtime_procedures;
                            auto enqueue_runtime_procedure = [&](quxlang::llvm_backend::runtime_procedure_reference const& reference, std::vector< quxlang::trace_frame > traceback) -> void
                    {
                        pending_runtime_procedures.push_back(pending_runtime_procedure_entry{
                            .reference = reference,
                            .traceback = std::move(traceback),
                        });
                    };
                            auto enqueue_runtime_procedure_dependencies = [&](quxlang::type_symbol const& caller, std::vector< quxlang::trace_frame > const& traceback) -> void
                    {
                        runtime_procedure_reference_locations const referenced_runtime_procedures = directly_referenced_runtime_procedure_locations(graph, caller, dependency_mode);
                        for (std::pair< quxlang::llvm_backend::runtime_procedure_reference const, std::optional< quxlang::source_location > > const& referenced_runtime_procedure : referenced_runtime_procedures)
                        {
                                    enqueue_runtime_procedure(referenced_runtime_procedure.first, make_dependency_traceback(traceback, caller, referenced_runtime_procedure.second));
                        }
                    };

                            auto collect_asm_routine = [&](quxlang::type_symbol const& asm_symbol, std::vector< quxlang::trace_frame > dependency_traceback) -> void
                    {
                        quxlang::type_symbol asm_body_symbol = asm_symbol;
                        if (asm_symbol.type_is< quxlang::instanciation_reference >())
                        {
                            asm_body_symbol = asm_symbol.get_as< quxlang::instanciation_reference >().temploid.templexoid;
                        }

                        if (asm_symbol.type_is< quxlang::instanciation_reference >() && !asm_callable_interfaces.contains(asm_symbol))
                        {
                            quxlang::asm_procedure selected_procedure = graph.make_request< quxlang::asm_procedure_from_symbol_query >(asm_symbol);
                            if (!selected_procedure.callable_interface.has_value())
                            {
                                throw quxlang::compiler_bug("Selected asm procedure has no callable interface: " + quxlang::to_string(asm_symbol));
                            }
                            asm_callable_interfaces.emplace(asm_symbol, *selected_procedure.callable_interface);
                        }

                        if (asm_routines.contains(asm_body_symbol))
                        {
                            return;
                        }

                        quxlang::asm_procedure procedure = graph.make_request< quxlang::asm_procedure_from_symbol_query >(asm_body_symbol);
                        asm_routines.emplace(asm_body_symbol, std::move(procedure));

                                quxlang::dependencies const& direct_dependencies = graph.make_request< quxlang::direct_dependencies_query >(quxlang::direct_dependencies_input{.symbol = asm_body_symbol, .set = dependency_mode});
                        functanoid_reference_locations referenced_functanoids;
                        for (std::pair< quxlang::type_symbol const, std::optional< quxlang::source_location > > const& dependency : direct_dependencies.functanoids)
                        {
                            record_referenced_functanoid(graph, referenced_functanoids, dependency.first, dependency.second);
                        }
                        for (std::pair< quxlang::type_symbol const, std::optional< quxlang::source_location > > const& referenced_functanoid : referenced_functanoids)
                        {
                            quxlang::type_symbol const& referenced_symbol = referenced_functanoid.first;
                            if (!referenced_symbol.type_is< quxlang::instanciation_reference >())
                            {
                                throw quxlang::compiler_bug("ASM dependency scan returned a non-instanciation reference: " + quxlang::to_string(referenced_symbol));
                            }
                                    enqueue_functanoid(referenced_symbol.as< quxlang::instanciation_reference >(), make_dependency_traceback(dependency_traceback, asm_body_symbol, referenced_functanoid.second));
                        }
                        for (quxlang::type_symbol const& referenced_object : direct_dependencies.global_roots)
                        {
                            if (!quxlang::llvm_backend::is_main_function_array_symbol(referenced_object) && graph.make_request< quxlang::symbol_type_query >(referenced_object) != quxlang::symbol_kind::global_variable)
                            {
                                throw quxlang::semantic_compilation_error("OBJECT_REF target is not a global object: " + quxlang::to_string(referenced_object));
                            }
                            if (!quxlang::llvm_backend::is_main_function_array_symbol(referenced_object) && !quxlang::llvm_backend::is_unit_test_object_symbol(referenced_object) && !quxlang::is_benchmark_object(referenced_object) && graph.make_request< quxlang::global_is_antestatal_static_query >(referenced_object))
                            {
                                enqueue_antestatal_global(referenced_object);
                            }
                        }
                    };

                    functanoid_reference_locations const root_dependencies = directly_referenced_functanoid_locations(graph, root_symbol, dependency_mode);
                    for (std::pair< quxlang::type_symbol const, std::optional< quxlang::source_location > > const& referenced_functanoid : root_dependencies)
                    {
                        quxlang::type_symbol const& referenced_symbol = referenced_functanoid.first;
                        if (!referenced_symbol.type_is< quxlang::instanciation_reference >())
                        {
                            throw quxlang::compiler_bug("VMIR2 dependency scan returned a non-instanciation reference: " + quxlang::to_string(referenced_symbol));
                        }
                                enqueue_functanoid(referenced_symbol.as< quxlang::instanciation_reference >(), make_dependency_traceback(root_traceback, root_symbol, referenced_functanoid.second));
                    }
                    enqueue_runtime_procedure_dependencies(root_symbol, root_traceback);
                            quxlang::dependencies const& root_direct_dependencies = graph.make_request< quxlang::direct_dependencies_query >(quxlang::direct_dependencies_input{.symbol = root_symbol, .set = dependency_mode});
                    for (quxlang::type_symbol const& global : root_direct_dependencies.antestatal_globals)
                    {
                        enqueue_antestatal_global(global);
                    }

                    if (runtime_program_start.has_value())
                    {
                        quxlang::ast2_symboid const symboid = graph.make_request< quxlang::symboid_query >(*runtime_program_start);
                        if (!symboid.type_is< quxlang::ast2_asm_procedure_declaration >())
                        {
                            throw quxlang::compiler_bug("Runtime PROGRAM_START was not an ASM_PROCEDURE after qxc resolved it");
                        }
                        collect_asm_routine(*runtime_program_start, {});
                    }

                    while (!pending_functanoids.empty() || !pending_runtime_procedures.empty() || !pending_antestatal_globals.empty())
                    {
                        while (!pending_antestatal_globals.empty())
                        {
                            quxlang::type_symbol global = std::move(pending_antestatal_globals.back());
                            pending_antestatal_globals.pop_back();

                                    quxlang::dependencies const& direct_dependencies = graph.make_request< quxlang::direct_dependencies_query >(quxlang::direct_dependencies_input{.symbol = global, .set = dependency_mode});
                            functanoid_reference_locations const referenced_functanoids = directly_referenced_functanoid_locations(graph, global, dependency_mode);
                            for (std::pair< quxlang::type_symbol const, std::optional< quxlang::source_location > > const& referenced_functanoid : referenced_functanoids)
                            {
                                if (!referenced_functanoid.first.type_is< quxlang::instanciation_reference >())
                                {
                                    throw quxlang::compiler_bug("Antestatal dependency scan returned a non-instanciation reference: " + quxlang::to_string(referenced_functanoid.first));
                                }
                                        enqueue_functanoid(referenced_functanoid.first.as< quxlang::instanciation_reference >(), make_dependency_traceback({}, global, referenced_functanoid.second));
                            }
                            enqueue_runtime_procedure_dependencies(global, {});
                            for (quxlang::type_symbol const& nested_global : direct_dependencies.antestatal_globals)
                            {
                                enqueue_antestatal_global(nested_global);
                            }
                        }

                        while (!pending_runtime_procedures.empty())
                        {
                            pending_runtime_procedure_entry pending_runtime_procedure = std::move(pending_runtime_procedures.back());
                            pending_runtime_procedures.pop_back();

                                    std::map< quxlang::llvm_backend::runtime_procedure_reference, quxlang::type_symbol >::const_iterator const existing_runtime = runtime_procedures.find(pending_runtime_procedure.reference);
                            quxlang::type_symbol runtime_symbol;
                            if (existing_runtime == runtime_procedures.end())
                            {
                                runtime_symbol = resolve_runtime_procedure_symbol(graph, target_config, pending_runtime_procedure.reference);
                                runtime_procedures.emplace(pending_runtime_procedure.reference, runtime_symbol);
                            }
                            else
                            {
                                runtime_symbol = existing_runtime->second;
                            }

                            if (!runtime_symbol.type_is< quxlang::instanciation_reference >())
                            {
                                throw quxlang::compiler_bug("Runtime procedure did not resolve to a functanoid: " + quxlang::to_string(runtime_symbol));
                            }
                            enqueue_functanoid(runtime_symbol.as< quxlang::instanciation_reference >(), std::move(pending_runtime_procedure.traceback));
                        }
                        if (pending_functanoids.empty())
                        {
                            continue;
                        }

                        std::pair< quxlang::instanciation_reference, std::vector< quxlang::trace_frame > > pending_functanoid = std::move(pending_functanoids.back());
                        pending_functanoids.pop_back();

                        quxlang::instanciation_reference functanoid = std::move(pending_functanoid.first);
                        std::vector< quxlang::trace_frame > dependency_traceback = std::move(pending_functanoid.second);
                        quxlang::type_symbol functanoid_symbol = functanoid;
                        if (tree_routines.contains(functanoid_symbol) || asm_callable_interfaces.contains(functanoid_symbol))
                        {
                            continue;
                        }

                        if (verbose)
                        {
                            std::cout << "Compiling VMIR2 function: " << quxlang::to_string(functanoid_symbol) << std::endl;
                        }

                        quxlang::type_symbol asm_declaration_symbol = functanoid_symbol;
                        if (functanoid_symbol.type_is< quxlang::instanciation_reference >())
                        {
                            asm_declaration_symbol = functanoid_symbol.get_as< quxlang::instanciation_reference >().temploid.templexoid;
                        }

                        quxlang::ast2_symboid const symboid = graph.make_request< quxlang::symboid_query >(asm_declaration_symbol);
                        if (symboid.type_is< quxlang::ast2_asm_procedure_declaration >())
                        {
                            collect_asm_routine(functanoid_symbol, std::move(dependency_traceback));
                            continue;
                        }
                        else if (symboid.type_is< quxlang::ast2_extern_procedure >())
                        {
                            continue;
                        }

                        quxlang::vmir2::functanoid_routine3 procedure;
                        try
                        {
                            procedure = graph.make_request< quxlang::vm_procedure3_query >(functanoid);
                        }
                        catch (quxlang::compilation_error& error)
                        {
                            error.traceback.insert(error.traceback.end(), dependency_traceback.begin(), dependency_traceback.end());
                            throw;
                        }

                        tree_routines.emplace(functanoid_symbol, procedure);

                        functanoid_reference_locations const referenced_functanoids = directly_referenced_functanoid_locations(graph, functanoid_symbol, dependency_mode);
                        for (std::pair< quxlang::type_symbol const, std::optional< quxlang::source_location > > const& referenced_functanoid : referenced_functanoids)
                        {
                            quxlang::type_symbol const& referenced_symbol = referenced_functanoid.first;
                            if (!referenced_symbol.type_is< quxlang::instanciation_reference >())
                            {
                                throw quxlang::compiler_bug("VMIR2 dependency scan returned a non-instanciation reference: " + quxlang::to_string(referenced_symbol));
                            }
                                    enqueue_functanoid(referenced_symbol.as< quxlang::instanciation_reference >(), make_dependency_traceback(dependency_traceback, functanoid_symbol, referenced_functanoid.second));
                        }
                        enqueue_runtime_procedure_dependencies(functanoid_symbol, dependency_traceback);
                                quxlang::dependencies const& direct_dependencies = graph.make_request< quxlang::direct_dependencies_query >(quxlang::direct_dependencies_input{.symbol = functanoid_symbol, .set = dependency_mode});
                        for (quxlang::type_symbol const& global : direct_dependencies.antestatal_globals)
                        {
                            enqueue_antestatal_global(global);
                        }
                    }

                    collected_routine_tree result;
                    result.routines = std::move(tree_routines);
                    return result;
                };

                        auto emit_vmir_tree = [&](collected_routine_tree const& tree) -> void
                {
                    for (std::pair< quxlang::type_symbol const, quxlang::vmir2::functanoid_routine3 > const& routine_entry : tree.routines)
                    {
                        quxlang::type_symbol const& routine_symbol = routine_entry.first;
                        quxlang::vmir2::functanoid_routine3 const& routine = routine_entry.second;
                        if (compiled_vmir2_routines.contains(routine_symbol))
                        {
                            continue;
                        }

                        quxlang::vmir2::assembler assembler(routine, source_index);
                        std::string const vmir_text = assembler.to_string(routine);
                        std::filesystem::path const vmir_path = write_vmir2_text_file(build_dir, routine_symbol, vmir_text);
                        if (verbose)
                        {
                            std::cout << "Wrote VMIR2: " << quxlang::to_string(routine_symbol) << " -> " << vmir_path.string() << std::endl;
                        }
                        compiled_vmir2_routines.insert(routine_symbol);
                    }
                };

                for (auto const& [module_name, _] : target_config.module_configurations)
                {
                    quxlang::type_symbol const module_symbol = quxlang::absolute_module_reference{.module_name = module_name};
                    std::set< quxlang::type_symbol > const static_tests = graph.make_request< quxlang::list_static_tests_query >(module_symbol);
                    for (quxlang::type_symbol const& static_test_symbol : static_tests)
                    {
                        if ((graph.make_request< quxlang::test_execution_status_query >(static_test_symbol)) == quxlang::test_execution_status::known_broken)
                        {
                            continue;
                        }

                        auto sym = graph.make_request< quxlang::symboid_query >(static_test_symbol);
                        if (!sym.type_is< quxlang::ast2_test >())
                        {
                            throw quxlang::compiler_bug("list_static_tests returned a non-static-test symbol: " + quxlang::to_string(static_test_symbol));
                        }

                        quxlang::ast2_test const& static_test_decl = sym.get_as< quxlang::ast2_test >();
                        if (static_test_decl.expected_mode == quxlang::static_test_expected_mode::expect_compilation_failure)
                        {
                            continue;
                        }

                        if (verbose)
                        {
                            std::cout << "Compiling STATIC_TEST VMIR2: " << quxlang::to_string(static_test_symbol) << std::endl;
                        }

                        quxlang::vmir2::functanoid_routine3 static_test_routine = graph.make_request< quxlang::static_test_vmir_query >(static_test_symbol);
                                if (target_config.backend == quxlang::backend_kind::cortado)
                                {
                                    collected_routine_tree tree;
                                    tree.routines.emplace(static_test_symbol, std::move(static_test_routine));
                                    emit_vmir_tree(tree);
                                }
                                else
                                {
                        emit_vmir_tree(collect_routine_tree(static_test_symbol, static_test_routine, {}, std::nullopt, quxlang::dependency_set::constexpr_));
                    }
                }
                        }

                for (std::pair< std::string const, quxlang::output_query_output > const& output_pair : outputs_to_compile)
                {
                    quxlang::output_query_output const& output_entry = output_pair.second;
                    for (std::string const& module_name : output_entry.module_names)
                    {
                        if (!target_config.module_configurations.contains(module_name))
                        {
                            throw quxlang::semantic_compilation_error("Target '" + target_name + "' output '" + output_entry.output_name + "' references unknown module '" + module_name + "'");
                        }
                    }

                    if (verbose)
                    {
                        std::cout << "Compiling VMIR2 output: " << output_entry.output_name << std::endl;
                    }

                            if (target_config.backend == quxlang::backend_kind::cortado)
                            {
                                quxlang::cortado_backend::cortado_compilable_unit const& packet = graph.make_request< quxlang::output_cortado_input_query >(output_entry.output_name);
                                collected_routine_tree tree;
                                tree.routines = packet.routines;
                                emit_vmir_tree(tree);
                                continue;
                            }

                    if (output_entry.type == quxlang::output_kind::unit_test_suite)
                    {
                        std::set< quxlang::type_symbol > unit_tests;
                        for (std::string const& module_name : output_entry.module_names)
                        {
                            quxlang::type_symbol const module_symbol = quxlang::absolute_module_reference{.module_name = module_name};
                            std::set< quxlang::type_symbol > const module_unit_tests = graph.make_request< quxlang::list_unit_tests_query >(module_symbol);
                            unit_tests.insert(module_unit_tests.begin(), module_unit_tests.end());
                        }
                        for (quxlang::type_symbol const& unit_test_symbol : unit_tests)
                        {
                            if ((graph.make_request< quxlang::test_execution_status_query >(unit_test_symbol)) == quxlang::test_execution_status::known_broken)
                            {
                                continue;
                            }

                            if (verbose)
                            {
                                std::cout << "Compiling UNIT_TEST VMIR2: " << quxlang::to_string(unit_test_symbol) << std::endl;
                            }

                            quxlang::vmir2::functanoid_routine3 unit_test_routine = graph.make_request< quxlang::unit_test_vmir_query >(unit_test_symbol);
                            emit_vmir_tree(collect_routine_tree(unit_test_symbol, unit_test_routine, {}, std::nullopt, quxlang::dependency_set::native));
                        }
                    }
                    else
                    {
                        if (!output_entry.main_functanoid.has_value())
                        {
                            throw quxlang::semantic_compilation_error("Output '" + output_entry.output_name + "' requires a main functanoid");
                        }

                        quxlang::instanciation_reference entry_functanoid = resolve_entry_functanoid(graph, output_entry.module_names.front(), *output_entry.main_functanoid);
                        if (output_entry.type == quxlang::output_kind::executable)
                        {
                            validate_executable_entry_signature(graph, entry_functanoid);
                        }
                        quxlang::vmir2::functanoid_routine3 entry_routine = graph.make_request< quxlang::vm_procedure3_query >(entry_functanoid);
                                std::optional< quxlang::type_symbol > const runtime_program_start = try_resolve_runtime_entrypoint(graph, target_config, "PROGRAM_START");
                        collected_routine_tree const output_tree = collect_routine_tree(entry_functanoid, entry_routine, {}, runtime_program_start, quxlang::dependency_set::native);
                        emit_vmir_tree(output_tree);
                    }

                            if (target_config.backend == quxlang::backend_kind::llvm)
                            {
                                std::vector< quxlang::llvm_output_query_input > identities = graph.make_request< quxlang::llvm_compilation_unit_identities_query >(output_entry.output_name);
                                for (quxlang::llvm_output_query_input const& identity : identities)
                                {
                                    quxlang::type_symbol symbol = identity.unit.type_is< quxlang::type_symbol >()
                                        ? identity.unit.get_as< quxlang::type_symbol >()
                                        : graph.make_request< quxlang::llvm_component_entry_query >({identity.output_name, identity.component}).target_name;
                                    auto const preoptimized = graph.make_request< quxlang::llvm_preoptimize_query >(identity);
                                    quxlang::llvm_backend::llvm_postoptimized_unit postoptimized = graph.make_request< quxlang::llvm_postoptimize_query >(identity);
                                    quxlang::llvm_backend::llvm_post_codegen_unit object = graph.make_request< quxlang::llvm_post_codegen_query >(identity);
                                    std::string component_output_name = output_entry.output_name + "." + quxlang::llvm_output_component_name(identity);
                                    std::filesystem::path input_output_module_path = write_output_module_input_llvm_text_file(build_dir, component_output_name, symbol, quxlang::llvm_backend::bitcode_to_ir_text(preoptimized.get().bitcode));
                                    std::filesystem::path final_output_module_path = write_output_module_final_llvm_text_file(build_dir, component_output_name, symbol, quxlang::llvm_backend::bitcode_to_ir_text(postoptimized.bitcode));
                                    std::filesystem::path final_output_module_object_path = write_output_module_final_object_file(build_dir, component_output_name, object.object_file);
                                    if (verbose)
                                    {
                                        std::cout << "Wrote input LLVM component: " << component_output_name << " -> " << input_output_module_path.string() << std::endl;
                                        std::cout << "Wrote final LLVM component: " << component_output_name << " -> " << final_output_module_path.string() << std::endl;
                                        std::cout << "Wrote post-codegen LLVM component object: " << component_output_name << " -> " << final_output_module_object_path.string() << std::endl;
                                    }
                                }
                            }
                }
                active_target_name.reset();
            }
            catch (quxlang::compilation_error const& error)
            {
                print_compilation_error(std::cerr, error, source_index.has_value() ? &*source_index : nullptr, active_target_name);
                any_failure = true;
                active_target_name.reset();
            }
        }

        return any_failure ? 1 : 0;
    }
    catch (quxlang::compilation_error const& error)
    {
        print_compilation_error(std::cerr, error, source_index.has_value() ? &*source_index : nullptr, active_target_name);
        return 1;
    }
    catch (quxlang::reproducibility_error const& error)
    {
        std::cerr << "Compiler exception: " << error.what() << std::endl;
        return 2;
    }
    }
};
} // namespace quxlang::qxc_detail

int main(int argc, char** argv)
{
    quxlang::qxc_detail::qxc_implementation implementation;
    return implementation.run(argc, argv);
}
