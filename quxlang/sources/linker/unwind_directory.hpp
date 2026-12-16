#ifndef QUXLANG_UNWIND_DIRECTORY_HEADER_GUARD
#define QUXLANG_UNWIND_DIRECTORY_HEADER_GUARD

#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include <llvm/ADT/bit.h>

#include <quxlang/data/machine.hpp>

namespace quxlang::detail
{
    /** The standard frame directory supports binary search on every native target. */
    inline constexpr std::string_view unwind_directory_symbol = "quxlang_unwind_directory";
    /** A reference to this symbol requests the additional eight-way frame directory. */
    inline constexpr std::string_view unwind_directory8_symbol = "quxlang_unwind_directory8";

    /** Object formats impose different limits on section names. */
    struct unwind_section_names
    {
        std::string_view standard;
        std::string_view keys;
        std::string_view locations;
    };

    /** The eight-way directory keeps all frame locations outside the search nodes. */
    struct unwind_tree_sections
    {
        std::size_t keys;
        std::size_t locations;
    };

    /** Section indices survive storage reallocation while the linker finishes image layout. */
    struct unwind_sections
    {
        std::size_t frames;
        std::size_t directory;
        std::optional< unwind_tree_sections > tree;
    };

    /** A relocated section and the virtual address of its first byte. */
    struct unwind_section_data
    {
        std::span< std::byte > contents;
        std::uint64_t address;
    };

    /** Equal instruction addresses use the descriptor address as a deterministic tie breaker. */
    struct unwind_directory_entry
    {
        std::uint64_t instruction;
        std::uint64_t descriptor;

        /** Orders the search keys and resolves duplicate starts in both directories. */
        auto operator<=>(unwind_directory_entry const&) const = default;
    };

    /** The eight-way index contains a metadata line, breadth-first nodes and a separate leaf location array. */
    struct unwind_tree_layout
    {
        static constexpr std::size_t fanout = 8;
        static constexpr std::size_t node_bytes = fanout * sizeof(std::uint64_t);
        std::size_t const leaves;
        std::size_t const branches;

        /** Computes the size of a complete left-packed tree with one partially occupied last level. */
        explicit unwind_tree_layout(std::size_t entries);

        /** Writes a complete line of signed 64-bit offsets per node and one location per leaf key. */
        void write(std::span< unwind_directory_entry const > entries, unwind_section_data keys,
                   unwind_section_data locations, llvm::endianness order) const;
    };

    /** Counts frame descriptions in the merged DWARF section before relocation. */
    auto unwind_frame_count(machine_target_info const& machine, std::span< std::byte const > frames) -> std::size_t;

    /** Reserves the standard search table and the two aligned sections used by SIMD lookup. */
    auto reserve_unwind_sections(machine_target_info const& machine, std::size_t frames, std::size_t count,
                                 bool needs_tree, unwind_section_names names,
                                 auto allocate) -> std::optional< unwind_sections >
    {
        if (count == 0)
        {
            return std::nullopt;
        }
        std::size_t width = machine.pointer_size_bytes();
        std::size_t size = 8 + width + count * 2 * width;
        unwind_sections sections{.frames = frames, .directory = allocate(names.standard, size, width)};
        if (needs_tree)
        {
            unwind_tree_layout layout(count);
            std::size_t alignment = unwind_tree_layout::node_bytes;
            sections.tree = unwind_tree_sections{
                .keys = allocate(names.keys, (1 + layout.branches + layout.leaves) * alignment, alignment),
                .locations = allocate(names.locations, layout.leaves * alignment, alignment)};
        }
        return sections;
    }

    /** Writes the directories from the final addresses of the relocated frame descriptions. */
    void write_unwind_directory(machine_target_info const& machine, unwind_section_data frames, unwind_section_data directory,
                                unwind_section_data keys, unwind_section_data locations);

    /** Resolves all section indices after layout and supplies the final buffers to the directory encoder. */
    void populate_unwind_sections(machine_target_info const& machine, unwind_sections const& indices, auto section)
    {
        unwind_section_data keys{};
        unwind_section_data locations{};
        if (indices.tree.has_value())
        {
            keys = section(indices.tree->keys);
            locations = section(indices.tree->locations);
        }
        write_unwind_directory(machine, section(indices.frames), section(indices.directory), keys, locations);
    }
}

#endif
