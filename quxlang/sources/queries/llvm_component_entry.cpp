// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/ast2/ast2_entity.hpp>
#include <quxlang/cpu_attributes.hpp>
#include <quxlang/data/contextual_type_reference.hpp>
#include <quxlang/exception.hpp>
#include <quxlang/llvm-backend.hpp>
#include <quxlang/manipulators/typeutils.hpp>
#include <quxlang/queries/specs/llvm_component_entry_spec.hpp>

#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "query_helpers.hpp"

rpnx::querygraph::coroutine< quxlang::llvm_output_unit_tests_spec > quxlang::llvm_output_unit_tests_impl(std::string const& output_name)
{
    auto const& output_info = co_await rpnx::querygraph::request< output_binary_information_query >(output_name);
    std::vector< llvm_backend::unit_test_entry > unit_test_entries;
    if (output_info.type != output_kind::unit_test_suite)
    {
        co_return unit_test_entries;
    }
    std::set< type_symbol > unit_tests;
    for (std::string const& module_name : output_info.module_names)
    {
        co_yield rpnx::querygraph::dependency< list_unit_tests_query >(type_symbol(absolute_module_reference{.module_name = module_name}));
    }
    for (std::string const& module_name : output_info.module_names)
    {
        auto const& module_unit_tests = co_await rpnx::querygraph::request< list_unit_tests_query >(absolute_module_reference{.module_name = module_name});
        unit_tests.insert(module_unit_tests.begin(), module_unit_tests.end());
    }
    for (type_symbol const& unit_test : unit_tests)
    {
        co_yield rpnx::querygraph::dependency< test_execution_status_query >(unit_test);
    }
    unit_test_entries.reserve(unit_tests.size());
    for (type_symbol const& unit_test : unit_tests)
    {
        test_execution_status status = co_await rpnx::querygraph::request< test_execution_status_query >(unit_test);
        if (status == test_execution_status::known_broken)
        {
            unit_test_entries.push_back(llvm_backend::unit_test_entry{.name = to_string(unit_test)});
            continue;
        }
        unit_test_entries.push_back(llvm_backend::unit_test_entry{
            .name = to_string(unit_test),
            .procedure_symbol = unit_test,
            .known_failing = status == test_execution_status::known_failing,
        });
    }
    co_return unit_test_entries;
}

rpnx::querygraph::coroutine< quxlang::llvm_attribute_detectors_spec > quxlang::llvm_attribute_detectors_impl(std::string const& output_name)
{
    std::map< std::string, type_symbol > detectors;
    auto const& output_steppings = co_await rpnx::querygraph::request< output_steppings_query >(output_name);
    if (output_steppings.size() <= 1)
    {
        co_return detectors;
    }
    auto const& target_config = co_await rpnx::querygraph::request< target_configuration_query >(std::monostate{});
    type_symbol runtime_context = absolute_module_reference{.module_name = "RUNTIME"};
    std::set< std::string > attributes;
    for (cpu_stepping_configuration const& stepping : output_steppings)
    {
        for (std::pair< std::string const, bool > const& attribute : stepping.attributes)
        {
            std::map< std::string, cpu_attribute_group >::const_iterator const group = cpu_attribute_groups.find(attribute.first);
            if (group == cpu_attribute_groups.end())
            {
                attributes.insert(attribute.first);
            }
            else
            {
                attributes.insert(group->second.attributes.begin(), group->second.attributes.end());
            }
        }
    }
    if (!attributes.empty() && !target_config.module_configurations.contains("RUNTIME"))
    {
        throw semantic_compilation_error("CPU stepping attribute detection requires MODULE(RUNTIME)");
    }

    for (std::string const& attribute : attributes)
    {
        type_symbol detector_declaration = subsymbol{
            .of = runtime_context,
            .name = "DETECT_" + attribute,
        };
        std::optional< type_symbol > const& resolved_detector = co_await rpnx::querygraph::request< lookup_query >(contextual_type_reference{
            .context = runtime_context,
            .type = detector_declaration,
        });
        if (!resolved_detector.has_value())
        {
            throw semantic_compilation_error("Could not resolve runtime CPU attribute detector " + to_string(detector_declaration));
        }

        std::optional< instanciation_reference > detector;
        if (resolved_detector->type_is< instanciation_reference >())
        {
            detector = resolved_detector->as< instanciation_reference >();
        }
        else
        {
            initialization_reference detector_call;
            if (resolved_detector->type_is< initialization_reference >())
            {
                detector_call = resolved_detector->as< initialization_reference >();
            }
            else
            {
                detector_call.initializee = *resolved_detector;
            }
            detector_call.lookup_kind = function_lookup_kind::invocation;
            detector = co_await rpnx::querygraph::request< instanciation_query >(std::move(detector_call));
        }
        if (!detector.has_value())
        {
            throw semantic_compilation_error("Runtime CPU attribute detector is not callable: " + to_string(detector_declaration));
        }
        if (!detector->params.positional.empty() || !detector->params.named.empty() || co_await rpnx::querygraph::request< functanoid_return_type_query >(*detector) != type_symbol(void_type{}))
        {
            throw semantic_compilation_error("Runtime CPU attribute detector must have signature FUNCTION(): " + to_string(*detector));
        }

        detectors.emplace(attribute, std::move(*detector));
    }
    co_return detectors;
}

rpnx::querygraph::coroutine< quxlang::llvm_component_entry_spec > quxlang::llvm_component_entry_impl(llvm_component_query_input const& input)
{
    rpnx::querygraph::request< output_binary_information_query > output_info_request(input.output_name);
    rpnx::querygraph::request< target_configuration_query > target_config_request(std::monostate{});

    rpnx::querygraph::request< machine_info_query > machine_request(std::monostate{});

    co_yield rpnx::querygraph::dependency(output_info_request);
    co_yield rpnx::querygraph::dependency(target_config_request);

    co_yield rpnx::querygraph::dependency(machine_request);

    output_query_output const& output_info = co_await output_info_request;
    target_configuration const& target_config = co_await target_config_request;

    machine_target_info const& machine = co_await machine_request;

    bool early_init = input.component == llvm_output_component::early_init;
    bool main_program = input.component == llvm_output_component::main_program;
    bool post_detect = input.component == llvm_output_component::post_detect;
    if (!early_init && !main_program && !post_detect)
    {
        throw compiler_bug("Unknown LLVM output component");
    }

    for (std::string const& module_name : output_info.module_names)
    {
        if (!target_config.module_configurations.contains(module_name))
        {
            throw semantic_compilation_error("Output '" + output_info.output_name + "' references unknown module '" + module_name + "'");
        }
    }
    if (!early_init && !is_executable_output(output_info.type))
    {
        throw semantic_compilation_error("Only executable and unit-test outputs have stepped LLVM components");
    }
    type_symbol output_module_context = absolute_module_reference{.module_name = output_info.module_names.front()};
    type_symbol entry_context;
    type_symbol contextual_entry;
    std::string entry_description;
    if (post_detect)
    {
        if (!target_config.module_configurations.contains("RUNTIME"))
        {
            throw semantic_compilation_error("Post-detect generation requires MODULE(RUNTIME)");
        }
        entry_context = absolute_module_reference{.module_name = "RUNTIME"};
        contextual_entry = subsymbol{
            .of = entry_context,
            .name = "POST_DETECT",
        };
        entry_description = "MODULE(RUNTIME)::POST_DETECT";
    }
    else if (output_info.type == output_kind::unit_test_suite)
    {
        if (output_info.main_functanoid.has_value())
        {
            throw semantic_compilation_error("Output '" + output_info.output_name + "' of type unit_test_suite cannot configure main_functanoid");
        }
        if (!target_config.module_configurations.contains("RUNTIME"))
        {
            throw semantic_compilation_error("unit_test_suite output requires MODULE(RUNTIME)::UNIT_TEST_MAIN");
        }
        entry_context = absolute_module_reference{.module_name = "RUNTIME"};
        contextual_entry = subsymbol{
            .of = entry_context,
            .name = "UNIT_TEST_MAIN",
        };
        entry_description = "MODULE(RUNTIME)::UNIT_TEST_MAIN";
    }
    else
    {
        if (!output_info.main_functanoid.has_value())
        {
            throw semantic_compilation_error("Output '" + output_info.output_name + "' requires a main functanoid");
        }
        entry_context = output_module_context;
        contextual_entry = with_context(*output_info.main_functanoid, entry_context);
        entry_description = "main functanoid '" + to_string(*output_info.main_functanoid) + "' in module '" + output_info.module_names.front() + "'";
    }

    auto const& resolved_entry = co_await rpnx::querygraph::request< lookup_query >(contextual_type_reference{
        .context = entry_context,
        .type = contextual_entry,
    });
    if (!resolved_entry.has_value())
    {
        throw semantic_compilation_error("Could not resolve " + entry_description);
    }

    std::optional< instanciation_reference > entry_functanoid;
    if (resolved_entry->type_is< instanciation_reference >())
    {
        entry_functanoid = resolved_entry->as< instanciation_reference >();
    }
    else
    {
        initialization_reference empty_call;
        if (resolved_entry->type_is< initialization_reference >())
        {
            empty_call = resolved_entry->as< initialization_reference >();
        }
        else
        {
            empty_call.initializee = *resolved_entry;
        }

        empty_call.lookup_kind = function_lookup_kind::invocation;
        rpnx::querygraph::request< instanciation_query > entry_instanciation_request(std::move(empty_call));
        co_yield rpnx::querygraph::dependency(entry_instanciation_request);
        entry_functanoid = co_await entry_instanciation_request;
    }

    if (!entry_functanoid.has_value())
    {
        throw semantic_compilation_error(entry_description + " is not callable as a concrete function");
    }
    if (post_detect)
    {
        if (!entry_functanoid->params.positional.empty() || !entry_functanoid->params.named.empty() || co_await rpnx::querygraph::request< functanoid_return_type_query >(*entry_functanoid) != type_symbol(void_type{}))
        {
            throw semantic_compilation_error("MODULE(RUNTIME)::POST_DETECT must have signature FUNCTION()");
        }
    }
    else if (is_executable_output(output_info.type))
    {
        if (!entry_functanoid->params.positional.empty() || !entry_functanoid->params.named.empty() || co_await rpnx::querygraph::request< functanoid_return_type_query >(*entry_functanoid) != type_symbol(int_type{.bits = 32, .has_sign = true}))
        {
            throw semantic_compilation_error(entry_description + " must have signature FUNCTION(): I32");
        }
    }

    llvm_component_entry result;
    result.target_name = std::move(*entry_functanoid);
    result.kind = output_info.type;
    result.root_routine = early_init && is_executable_output(output_info.type)
        ? llvm_backend::root_routine_emission::external_declaration : llvm_backend::root_routine_emission::definition;
    if (post_detect)
    {
        result.post_detect_functanoid = result.target_name;
    }

    std::optional< type_symbol > runtime_program_start_candidate;
    std::optional< rpnx::querygraph::request< symboid_query > > runtime_program_start_request;
    std::optional< rpnx::querygraph::request< symboid_query > > runtime_check_stack_request;
    std::string selected_runtime_start_name = "PROGRAM_START";
    if (early_init && target_config.module_configurations.contains("RUNTIME"))
    {
        type_symbol runtime_start = subsymbol{
            .of = absolute_module_reference{.module_name = "RUNTIME"},
            .name = selected_runtime_start_name,
        };
        runtime_program_start_candidate = runtime_start;
        runtime_program_start_request.emplace(runtime_start);
        co_yield rpnx::querygraph::dependency(*runtime_program_start_request);
    }
    if (early_init && machine.os_type == os::windows)
    {
        if (!target_config.module_configurations.contains("RUNTIME"))
        {
            throw semantic_compilation_error("Windows LLVM output requires MODULE(RUNTIME)::CHECK_STACK");
        }
        runtime_check_stack_request.emplace(llvm_backend::runtime_check_stack_symbol());
        co_yield rpnx::querygraph::dependency(*runtime_check_stack_request);
    }

    if (early_init && (is_executable_output(output_info.type)) && target_config.module_configurations.contains("RUNTIME"))
    {
        type_symbol runtime_context = absolute_module_reference{.module_name = "RUNTIME"};
        std::string post_detect_name = "POST_DETECT";
        type_symbol post_detect_declaration = subsymbol{
            .of = runtime_context,
            .name = post_detect_name,
        };
        ast2_symboid const& post_detect_symboid = co_await rpnx::querygraph::request< symboid_query >(post_detect_declaration);
        if (!post_detect_symboid.type_is< std::monostate >())
        {
            std::optional< type_symbol > const& resolved_post_detect = co_await rpnx::querygraph::request< lookup_query >(contextual_type_reference{
                .context = runtime_context,
                .type = post_detect_declaration,
            });
            if (resolved_post_detect.has_value())
            {
                std::optional< instanciation_reference > post_detect_functanoid;
                if (resolved_post_detect->type_is< instanciation_reference >())
                {
                    post_detect_functanoid = resolved_post_detect->as< instanciation_reference >();
                }
                else
                {
                    initialization_reference post_detect_call;
                    if (resolved_post_detect->type_is< initialization_reference >())
                    {
                        post_detect_call = resolved_post_detect->as< initialization_reference >();
                    }
                    else
                    {
                        post_detect_call.initializee = *resolved_post_detect;
                    }
                    post_detect_call.lookup_kind = function_lookup_kind::invocation;
                    post_detect_functanoid = co_await rpnx::querygraph::request< instanciation_query >(std::move(post_detect_call));
                }
                if (!post_detect_functanoid.has_value() || !post_detect_functanoid->params.positional.empty() || !post_detect_functanoid->params.named.empty() || co_await rpnx::querygraph::request< functanoid_return_type_query >(*post_detect_functanoid) != type_symbol(void_type{}))
                {
                    throw semantic_compilation_error("MODULE(RUNTIME)::POST_DETECT must have signature FUNCTION()");
                }

                result.post_detect_functanoid = std::move(*post_detect_functanoid);
            }
        }
    }

    std::optional< type_symbol > runtime_program_start;
    if (runtime_program_start_request.has_value())
    {
        ast2_symboid const& runtime_symboid = co_await *runtime_program_start_request;
        if (!runtime_symboid.type_is< std::monostate >())
        {
            if (!runtime_symboid.type_is< ast2_asm_procedure_declaration >())
            {
                throw semantic_compilation_error("RUNTIME_MODULE::" + selected_runtime_start_name + " must be an ASM_PROCEDURE");
            }
            runtime_program_start = *runtime_program_start_candidate;
            if (is_executable_output(output_info.type) && (machine.uses_elf_linker() || (machine.os_type == os::macos && machine.binary_type == binary::macho) || (machine.os_type == os::windows && machine.binary_type == binary::pe)))
            {
                result.executable_entry_symbol = to_string(*runtime_program_start);
            }
        }
    }
    else if (early_init && output_info.type == output_kind::unit_test_suite)
    {
        throw semantic_compilation_error("unit_test_suite output requires MODULE(RUNTIME)::PROGRAM_START");
    }

    if (early_init && output_info.type == output_kind::unit_test_suite && !runtime_program_start.has_value())
    {
        throw semantic_compilation_error("unit_test_suite output requires MODULE(RUNTIME)::PROGRAM_START");
    }
    if (early_init && machine.is_bsd() && is_executable_output(output_info.type) && !runtime_program_start.has_value())
    {
        throw semantic_compilation_error("BSD executables require MODULE(RUNTIME)::" + selected_runtime_start_name);
    }

    if (runtime_program_start)
    {
        result.runtime_asm_roots.push_back(std::move(*runtime_program_start));
    }
    if (runtime_check_stack_request.has_value())
    {
        ast2_symboid const& runtime_symboid = co_await *runtime_check_stack_request;
        if (!runtime_symboid.type_is< ast2_asm_procedure_declaration >())
        {
            throw semantic_compilation_error("MODULE(RUNTIME)::CHECK_STACK must be an ASM_PROCEDURE");
        }
        result.runtime_asm_roots.push_back(llvm_backend::runtime_check_stack_symbol());
    }
    co_return result;
}
