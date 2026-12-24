// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/exception.hpp>
#include <quxlang/queries/specs/output_binaries_check_spec.hpp>

#include <vector>

rpnx::querygraph::coroutine< quxlang::output_binaries_check_spec > quxlang::output_binaries_check_impl(std::monostate)
{
    co_yield rpnx::querygraph::dependency< run_static_tests_query >(std::monostate{});
    auto const& output_information = co_await rpnx::querygraph::request< output_binaries_information_query >(std::monostate{});
    backend_kind const backend = co_await rpnx::querygraph::request< target_backend_query >(std::monostate{});

    if (backend == backend_kind::cortado)
    {
        for (std::pair< std::string const, output_query_output > const& output_entry : output_information)
        {
            co_yield rpnx::querygraph::dependency< output_cortado_input_query >(output_entry.first);
        }
        for (std::pair< std::string const, output_query_output > const& output_entry : output_information)
        {
            co_await rpnx::querygraph::request< output_cortado_input_query >(output_entry.first);
        }
        co_await rpnx::querygraph::request< run_static_tests_query >(std::monostate{});
        co_return true;
    }
    if (backend != backend_kind::llvm)
    {
        throw compiler_bug("Unsupported target backend");
    }

    // Every partition of a component shares the same reachable procedures, objects and types.
    std::vector< rpnx::querygraph::request< llvm_unit_check_query > > checks;
    for (auto const& [name, output] : output_information)
    {
        co_yield rpnx::querygraph::dependency< llvm_output_component_identities_query >(name);
    }
    for (auto const& [name, output] : output_information)
    {
        auto const& components = co_await rpnx::querygraph::request< llvm_output_component_identities_query >(name);
        for (auto const& component : components)
        {
            checks.emplace_back(component);
            co_yield rpnx::querygraph::dependency(checks.back());
        }
    }
    co_await rpnx::querygraph::request< run_static_tests_query >(std::monostate{});
    for (rpnx::querygraph::request< llvm_unit_check_query >& check : checks)
    {
        co_await std::move(check);
    }
    co_return true;
}
