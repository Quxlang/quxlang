#include "unwind_directory.hpp"

#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

#include <llvm/BinaryFormat/Dwarf.h>
#include <llvm/DebugInfo/DWARF/DWARFDataExtractor.h>
#include <llvm/DebugInfo/DWARF/DWARFDebugFrame.h>
#include <llvm/Support/Endian.h>
#include <llvm/Support/Error.h>
#include <llvm/TargetParser/Triple.h>

#include <quxlang/data/compilation_result.hpp>
#include <quxlang/manipulators/llvm_lookup.hpp>

namespace quxlang::detail
{
    auto unwind_frame_count(machine_target_info const& machine, std::span< std::byte const > frames) -> std::size_t
    {
        llvm::Triple triple(lookup_llvm_triple(machine));
        llvm::endianness order = triple.isLittleEndian() ? llvm::endianness::little : llvm::endianness::big;
        std::size_t count = 0;
        while (!frames.empty())
        {
            if (frames.size() < 4)
            {
                throw semantic_compilation_error("Truncated DWARF frame length");
            }
            std::uint32_t length = llvm::support::endian::read32(frames.data(), order);
            frames = frames.subspan(4);
            if (length == 0)
            {
                continue;
            }
            if (length == 0xffffffff || length < 4 || length > frames.size())
            {
                throw semantic_compilation_error("Invalid DWARF frame length");
            }
            if (llvm::support::endian::read32(frames.data(), order) != 0)
            {
                ++count;
            }
            frames = frames.subspan(length);
        }
        std::size_t width = machine.pointer_size_bytes();
        std::size_t capacity = (std::numeric_limits< std::size_t >::max() - 8 - width) / (2 * width);
        if (count > std::numeric_limits< std::uint32_t >::max() || count > capacity)
        {
            throw semantic_compilation_error("DWARF directory exceeds the representable frame count");
        }
        return count;
    }

    unwind_tree_layout::unwind_tree_layout(std::size_t entries)
        : leaves(entries / fanout + (entries % fanout != 0)),
          branches(leaves > 1 ? 1 + (leaves - 2) / (fanout - 1) : 0)
    {
        if (1 + branches + leaves > std::numeric_limits< std::size_t >::max() / node_bytes)
        {
            throw semantic_compilation_error("DWARF search tree exceeds the linker's address space");
        }
    }

    void unwind_tree_layout::write(std::span< unwind_directory_entry const > entries, unwind_section_data keys,
                                   unwind_section_data locations, llvm::endianness order) const
    {
        std::size_t nodes = branches + leaves;
        if (keys.contents.size() != (1 + nodes) * node_bytes || locations.contents.size() != leaves * node_bytes ||
            keys.address % node_bytes != 0 || locations.address % node_bytes != 0)
        {
            throw compiler_bug("Invalid layout of the eight-way DWARF directory");
        }

        // The first cache line contains the navigation constants. Node zero starts on the next line.
        llvm::support::endian::write64(keys.contents.data(), branches, order);
        llvm::support::endian::write64(keys.contents.data() + 8, nodes - 1, order);
        llvm::support::endian::write64(keys.contents.data() + 16, locations.address - keys.address, order);
        llvm::support::endian::write64(keys.contents.data() + 24, entries.size(), order);
        std::span< std::byte > tree = keys.contents.subspan(node_bytes);

        // In the complete array layout the deepest leaves are leftmost. The remaining leaves
        // precede them in storage, at the end of the penultimate level.
        std::size_t leaf = 0;
        while (leaf < branches)
        {
            leaf = fanout * leaf + 1;
        }
        for (std::size_t ordinal = 0; ordinal < leaves; ++ordinal)
        {
            for (std::size_t slot = 0; slot < fanout; ++slot)
            {
                // Duplicating the final entry permits a complete SIMD load at a partial leaf.
                std::size_t index = std::min(ordinal * fanout + slot, entries.size() - 1);
                std::size_t offset = leaf * node_bytes + slot * sizeof(std::uint64_t);
                llvm::support::endian::write64(tree.data() + offset, entries[index].instruction - keys.address, order);
                llvm::support::endian::write64(locations.contents.data() + (offset - branches * node_bytes),
                                               entries[index].descriptor - keys.address, order);
            }
            ++leaf;
            if (leaf == nodes)
            {
                leaf = branches;
            }
        }

        // Fill parents bottom-up. Right-align the final branch's children so that the
        // search can select its last child before the SIMD comparison completes.
        for (std::size_t remaining = branches; remaining != 0; --remaining)
        {
            std::size_t parent = remaining - 1;
            std::size_t first = parent * fanout + 1;
            std::size_t padding = fanout - std::min(fanout, nodes - first);
            for (std::size_t slot = 0; slot < fanout; ++slot)
            {
                std::size_t child = first + (std::max(slot, padding) - padding);
                std::copy_n(tree.data() + child * node_bytes, sizeof(std::uint64_t),
                            tree.data() + parent * node_bytes + slot * sizeof(std::uint64_t));
            }
        }
    }

    void write_unwind_directory(machine_target_info const& machine, unwind_section_data frame_section, unwind_section_data header,
                                unwind_section_data keys, unwind_section_data locations)
    {
        std::span< std::byte const > frames = frame_section.contents;
        std::uint64_t frame_address = frame_section.address;
        std::span< std::byte > directory = header.contents;
        std::uint64_t directory_address = header.address;
        llvm::Triple triple(lookup_llvm_triple(machine));
        llvm::DWARFDebugFrame descriptions(triple.getArch(), true, frame_address);
        llvm::StringRef bytes(reinterpret_cast< char const* >(frames.data()), frames.size());
        llvm::DWARFDataExtractor data(bytes, triple.isLittleEndian(), machine.pointer_size_bytes());
        if (llvm::Error error = descriptions.parse(data))
        {
            throw semantic_compilation_error("Invalid relocated DWARF unwind information: " + llvm::toString(std::move(error)));
        }

        std::size_t width = machine.pointer_size_bytes();
        std::size_t header_size = 8 + width;
        std::vector< unwind_directory_entry > entries;
        entries.reserve(directory.size() / (2 * width));
        for (llvm::dwarf::FrameEntry const& entry : descriptions.entries())
        {
            if (llvm::dwarf::FDE const* frame = llvm::dyn_cast< llvm::dwarf::FDE >(&entry))
            {
                entries.emplace_back(frame->getInitialLocation(), frame_address + frame->getOffset());
            }
        }
        if (directory.size() != header_size + entries.size() * 2 * width)
        {
            throw compiler_bug("DWARF frame count changed after relocation");
        }
        std::ranges::sort(entries);

        // The frame section pointer is PC-relative. Both addresses of each search entry are
        // relative to the directory, so loading the image at a different base needs no fixups.
        llvm::endianness order = triple.isLittleEndian() ? llvm::endianness::little : llvm::endianness::big;
        if (!keys.contents.empty())
        {
            unwind_tree_layout layout(entries.size());
            layout.write(entries, keys, locations, order);
        }

        // Each displacement uses the full address width of the target. The frame count is a udata4.
        std::uint8_t encoding = width == 8 ? llvm::dwarf::DW_EH_PE_sdata8 : llvm::dwarf::DW_EH_PE_sdata4;
        directory[0] = std::byte{1};
        directory[1] = static_cast< std::byte >(llvm::dwarf::DW_EH_PE_pcrel | encoding);
        directory[2] = std::byte{llvm::dwarf::DW_EH_PE_udata4};
        directory[3] = static_cast< std::byte >(llvm::dwarf::DW_EH_PE_datarel | encoding);
        auto write_displacement = [&](std::size_t offset, std::uint64_t displacement)
        {
            if (width == 8)
            {
                llvm::support::endian::write64(directory.data() + offset, displacement, order);
            }
            else
            {
                llvm::support::endian::write32(directory.data() + offset, static_cast< std::uint32_t >(displacement), order);
            }
        };
        write_displacement(4, frame_address - (directory_address + 4));
        llvm::support::endian::write32(directory.data() + 4 + width, static_cast< std::uint32_t >(entries.size()), order);
        for (std::size_t index = 0; index < entries.size(); ++index)
        {
            std::size_t offset = header_size + index * 2 * width;
            write_displacement(offset, entries[index].instruction - directory_address);
            write_displacement(offset + width, entries[index].descriptor - directory_address);
        }
    }
}
