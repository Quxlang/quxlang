// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/data/compilation_result.hpp>
#include <quxlang/linker/elf_linker.hpp>
#include <quxlang/linker/macho_linker.hpp>
#include <quxlang/linker/pe_linker.hpp>
#include <quxlang/manipulators/typeutils.hpp>
#include <quxlang/queries/output_llvm_input.hpp>
#include <quxlang/queries/specs/llvm_output_binary_artifact_spec.hpp>

#include <map>
#include <set>
#include <utility>
#include <vector>

rpnx::querygraph::coroutine< quxlang::llvm_output_binary_artifact_spec > quxlang::llvm_output_binary_artifact_impl(std::string input)
{
    output_query_output const& output_info = co_await rpnx::querygraph::request< output_binary_information_query >(input);
    target_configuration const& target_config = co_await rpnx::querygraph::request< target_configuration_query >(std::monostate{});
    backend_llvm_options const& llvm_options = co_await rpnx::querygraph::request< output_llvm_backend_options_query >(input);
    auto const& early_init_input = co_await rpnx::querygraph::request< llvm_component_entry_query >({input, llvm_output_component::early_init});
    std::vector< llvm_output_query_input > const& identities = co_await rpnx::querygraph::request< llvm_compilation_unit_identities_query >(input);
    for (llvm_output_query_input const& identity : identities)
    {
        co_yield rpnx::querygraph::dependency< llvm_post_codegen_query >(identity);
    }
    if (identities.empty())
    {
        throw compiler_bug("LLVM compilation produced no native linker inputs");
    }
    auto const& components = co_await rpnx::querygraph::request< llvm_output_component_identities_query >(input);
    std::vector< llvm_component_imports_query::output_type const* > component_imports;
    for (auto const& component : components)
    {
        if (component.stepping_index == 0)
        {
            component_imports.push_back(&(co_await rpnx::querygraph::request< llvm_component_imports_query >({input, component.component})));
        }
    }
    std::vector< std::vector< std::byte > > object_files;
    object_files.reserve(identities.size());
    for (auto const& identity : identities)
    {
        auto const& object = co_await rpnx::querygraph::request< llvm_post_codegen_query >(identity);
        object_files.push_back(object.object_file);
    }
    llvm_backend::llvm_postoptimized_unit const& first_unit = co_await rpnx::querygraph::request< llvm_postoptimize_query >(identities.front());

    if (is_executable_output(output_info.type) && target_config.target_output_config.uses_elf_linker())
    {
        std::string entry_symbol = early_init_input.executable_entry_symbol.value_or("_start");
        elf_link_options link_options{
            .preserve_debug_information = build_type_has_debug_information(*llvm_options.build_type),
            .preserve_symbols = build_type_has_debug_information(*llvm_options.build_type),
            .source_filename = first_unit.source_filename,
        };
        if (link_options.preserve_debug_information)
        {
            auto add_symbol_display_name = [&](type_symbol const& symbol)
            {
                auto name = to_string(symbol);
                link_options.symbol_display_names.emplace(name, name);
            };
            for (auto const& component : components)
            {
                if (component.stepping_index != 0)
                {
                    continue;
                }
                llvm_component_query_input key{input, component.component};
                auto const& entry = co_await rpnx::querygraph::request< llvm_component_entry_query >(key);
                auto const& procedures = co_await rpnx::querygraph::request< llvm_component_procedures_query >(key);
                auto const& objects = co_await rpnx::querygraph::request< llvm_component_objects_query >(key);
                add_symbol_display_name(entry.target_name);
                for (auto const& procedure : procedures.inlinable_functions)
                {
                    add_symbol_display_name(procedure);
                }
                for (auto const& assembly : procedures.asm_functions)
                {
                    add_symbol_display_name(assembly);
                }
                for (auto const& [symbol, object] : objects)
                {
                    add_symbol_display_name(symbol);
                }
            }
        }
        std::map< std::string, elf_dynamic_import > imports_by_relocation_symbol;
        for (auto const* imports : component_imports)
        {
            for (auto const& [symbol, external] : *imports)
            {
                std::string relocation_symbol_name = external.name;
                if (external.version && !external.version->empty())
                {
                    relocation_symbol_name += "@" + *external.version;
                }
                imports_by_relocation_symbol.emplace(relocation_symbol_name, elf_dynamic_import{
                    .relocation_symbol_name = relocation_symbol_name,
                    .symbol_name = external.name,
                    .library_name = external.library,
                    .version = external.version.value_or(""),
                    .optional = external.optional,
                });
            }
        }
        link_options.dynamic_imports.reserve(imports_by_relocation_symbol.size());
        for (auto& [name, import] : imports_by_relocation_symbol)
        {
            link_options.dynamic_imports.push_back(std::move(import));
        }

        elf_linker linker;
        co_return linker.link_executable(target_config.target_output_config, object_files, entry_symbol, link_options);
    }

    if ((is_executable_output(output_info.type)) && target_config.target_output_config.os_type == os::macos && target_config.target_output_config.binary_type == binary::macho)
    {
        std::string entry_symbol = early_init_input.executable_entry_symbol.value_or("_start");
        std::map< std::string, macho_dynamic_import > imports_by_relocation_symbol;
        for (auto const* imports : component_imports)
        {
            for (auto const& [symbol, external] : *imports)
            {
                if (external.version)
                {
                    throw semantic_compilation_error("Mach-O extern procedures do not support symbol versions: " +
                                                     to_string(symbol));
                }

                macho_dynamic_import import{
                    .relocation_symbol_name = external.name,
                    .symbol_name = external.name,
                    .library_name = external.library,
                    .optional = external.optional,
                };
                std::pair< std::map< std::string, macho_dynamic_import >::iterator, bool > inserted =
                    imports_by_relocation_symbol.emplace(import.relocation_symbol_name, import);
                if (!inserted.second && (inserted.first->second.symbol_name != import.symbol_name ||
                                         inserted.first->second.library_name != import.library_name ||
                                         inserted.first->second.optional != import.optional))
                {
                    throw semantic_compilation_error("Conflicting Mach-O dynamic import metadata for symbol: " +
                                                     import.relocation_symbol_name);
                }
            }
        }

        std::vector< macho_dynamic_import > imports;
        imports.reserve(imports_by_relocation_symbol.size());
        for (std::pair< std::string const, macho_dynamic_import >& import : imports_by_relocation_symbol)
        {
            imports.push_back(std::move(import.second));
        }
        macho_linker linker;
        co_return linker.link_macos_executable(target_config.target_output_config, object_files, entry_symbol,
                                               macho_link_options{
                                                   .preserve_debug_information = build_type_has_debug_information(*llvm_options.build_type),
                                                   .macho_config = target_config.macho_config,
                                                   .signature_identifier = input,
                                                   .dynamic_imports = std::move(imports),
                                               });
    }

    if ((is_executable_output(output_info.type)) && target_config.target_output_config.os_type == os::windows && target_config.target_output_config.binary_type == binary::pe)
    {
        std::string entry_symbol = early_init_input.executable_entry_symbol.value_or("mainCRTStartup");
        std::vector< pe_dynamic_import > imports;
        std::set< std::pair< std::string, std::string > > imported_symbols;
        for (auto const* component : component_imports)
        {
            for (auto const& [symbol, external] : *component)
            {
                if (imported_symbols.emplace(external.name, external.library).second)
                {
                    imports.push_back(pe_dynamic_import{
                        .symbol_name = external.name,
                        .library_name = external.library,
                        .optional = external.optional,
                    });
                }
            }
        }
        pe_linker linker;
        co_return linker.link_windows_executable(target_config.target_output_config, object_files, entry_symbol, pe_link_options{.preserve_debug_information = build_type_has_debug_information(*llvm_options.build_type), .dynamic_imports = std::move(imports)});
    }

    throw quxlang::semantic_compilation_error("LLVM output kind is not supported for output '" + input + "'");
}
