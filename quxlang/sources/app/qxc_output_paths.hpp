// Copyright 2024-2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_SOURCES_APP_QXC_OUTPUT_PATHS_HEADER_GUARD
#define QUXLANG_SOURCES_APP_QXC_OUTPUT_PATHS_HEADER_GUARD

#include <quxlang/blake2b.hpp>

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>

namespace quxlang::qxc_detail
{
    inline constexpr std::size_t max_vmir2_path_component_length = 200;

    /**
     * Bounds the path contributed by a generated name. Nested instantiations can
     * exceed the filesystem's full path limit even with short directory components.
     * A separate directory distinguishes digests from literal output names.
     */
    inline auto make_artifact_output_path(std::filesystem::path const& build_dir, std::string const& mangled_stem, std::string const& extension) -> std::filesystem::path
    {
        if (mangled_stem.size() + extension.size() <= max_vmir2_path_component_length)
        {
            return build_dir / (mangled_stem + extension);
        }

        std::string digest = blake2b::hex(std::as_bytes(std::span(mangled_stem)));
        return build_dir / "hashed.dir" / (digest + extension);
    }

    /**
     * Builds a VMIR2 output path whose individual filesystem components stay within the qxc filename budget.
     */
    inline auto make_vmir2_output_path(std::filesystem::path const& build_dir, std::string const& mangled_stem) -> std::filesystem::path
    {
        return make_artifact_output_path(build_dir, mangled_stem, ".functanoid.vmir2");
    }

    /**
     * Builds an input textual LLVM output path whose individual filesystem components stay within the qxc filename budget.
     */
    inline auto make_input_llvm_output_path(std::filesystem::path const& build_dir, std::string const& mangled_stem) -> std::filesystem::path
    {
        return make_artifact_output_path(build_dir, mangled_stem, ".functanoid.input.llvm");
    }

    /**
     * Builds a final textual LLVM output path whose individual filesystem components stay within the qxc filename budget.
     */
    inline auto make_final_llvm_output_path(std::filesystem::path const& build_dir, std::string const& mangled_stem) -> std::filesystem::path
    {
        return make_artifact_output_path(build_dir, mangled_stem, ".functanoid.final.llvm");
    }

    /**
     * Builds an input object output path whose individual filesystem components stay within the qxc filename budget.
     */
    inline auto make_input_object_output_path(std::filesystem::path const& build_dir, std::string const& mangled_stem) -> std::filesystem::path
    {
        return make_artifact_output_path(build_dir, mangled_stem, ".functanoid.input.o");
    }

    /**
     * Builds a final object output path whose individual filesystem components stay within the qxc filename budget.
     */
    inline auto make_final_object_output_path(std::filesystem::path const& build_dir, std::string const& mangled_stem) -> std::filesystem::path
    {
        return make_artifact_output_path(build_dir, mangled_stem, ".functanoid.final.o");
    }

    /**
     * Builds an assembly text output path for one asm procedure.
     */
    inline auto make_asm_source_output_path(std::filesystem::path const& build_dir, std::string const& mangled_stem) -> std::filesystem::path
    {
        return make_artifact_output_path(build_dir, mangled_stem, ".s");
    }

    /**
     * Builds an object output path for one standalone asm procedure.
     */
    inline auto make_asm_object_output_path(std::filesystem::path const& build_dir, std::string const& mangled_stem) -> std::filesystem::path
    {
        return make_artifact_output_path(build_dir, mangled_stem, ".o");
    }

    /**
     * Builds an aggregated input output-module LLVM path for one qxc output entry.
     */
    inline auto make_output_module_input_llvm_output_path(std::filesystem::path const& build_dir, std::string const& output_name) -> std::filesystem::path
    {
        std::filesystem::path path(output_name);
        return make_artifact_output_path(build_dir / path.parent_path(), path.filename().string(), ".module.input.llvm");
    }

    /**
     * Builds an aggregated final output-module LLVM path for one qxc output entry.
     */
    inline auto make_output_module_final_llvm_output_path(std::filesystem::path const& build_dir, std::string const& output_name) -> std::filesystem::path
    {
        std::filesystem::path path(output_name);
        return make_artifact_output_path(build_dir / path.parent_path(), path.filename().string(), ".module.final.llvm");
    }

    /**
     * Builds an aggregated input output-module object path for one qxc output entry.
     */
    inline auto make_output_module_input_object_output_path(std::filesystem::path const& build_dir, std::string const& output_name) -> std::filesystem::path
    {
        std::filesystem::path path(output_name);
        return make_artifact_output_path(build_dir / path.parent_path(), path.filename().string(), ".module.input.o");
    }

    /**
     * Builds an aggregated output-module final object path for one qxc output entry.
     */
    inline auto make_output_module_final_object_output_path(std::filesystem::path const& build_dir, std::string const& output_name) -> std::filesystem::path
    {
        std::filesystem::path path(output_name);
        return make_artifact_output_path(build_dir / path.parent_path(), path.filename().string(), ".module.final.o");
    }

} // namespace quxlang::qxc_detail

#endif // QUXLANG_SOURCES_APP_QXC_OUTPUT_PATHS_HEADER_GUARD
