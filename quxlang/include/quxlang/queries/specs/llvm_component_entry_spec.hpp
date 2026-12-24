// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_ENTRY_SPEC_HEADER_GUARD
#define QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_ENTRY_SPEC_HEADER_GUARD

#include <quxlang/queries/functanoid_return_type.hpp>
#include <quxlang/queries/instanciation.hpp>
#include <quxlang/queries/list_unit_tests.hpp>
#include <quxlang/queries/llvm_component_entry.hpp>
#include <quxlang/queries/lookup.hpp>
#include <quxlang/queries/machine_info.hpp>
#include <quxlang/queries/output_binary_information.hpp>
#include <quxlang/queries/output_steppings.hpp>
#include <quxlang/queries/symboid.hpp>
#include <quxlang/queries/target_configuration.hpp>
#include <quxlang/queries/test_execution_status.hpp>
#include <rpnx/querygraph/querygraph.hpp>

namespace quxlang
{
    struct llvm_output_unit_tests_spec
    {
        using query = llvm_output_unit_tests_query;
        using dependencies = rpnx::typelist< output_binary_information_query, list_unit_tests_query, test_execution_status_query >;
    };

    rpnx::querygraph::coroutine< llvm_output_unit_tests_spec > llvm_output_unit_tests_impl(std::string const& output_name);

    struct llvm_attribute_detectors_spec
    {
        using query = llvm_attribute_detectors_query;
        using dependencies = rpnx::typelist< output_steppings_query, target_configuration_query, lookup_query, instanciation_query, functanoid_return_type_query >;
    };

    rpnx::querygraph::coroutine< llvm_attribute_detectors_spec > llvm_attribute_detectors_impl(std::string const& output_name);

    struct llvm_component_entry_spec
    {
        using query = llvm_component_entry_query;
        using dependencies = rpnx::typelist< output_binary_information_query, target_configuration_query, machine_info_query, lookup_query, instanciation_query, functanoid_return_type_query, symboid_query >;
    };

    rpnx::querygraph::coroutine< llvm_component_entry_spec > llvm_component_entry_impl(llvm_component_query_input const& input);
} // namespace quxlang

#endif // QUXLANG_QUERIES_SPECS_LLVM_COMPONENT_ENTRY_SPEC_HEADER_GUARD
