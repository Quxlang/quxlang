#include <mimalloc-new-delete.h>

#include "mixed_bulk.hpp"

#include <charconv>
#include <string_view>

/** Selects the exact live-byte budget and release order for each mixed-size pass. */
int main(int argc, char** argv)
{
    if (argc != 4) { return 2; }
    std::size_t cycles{};
    std::size_t memory{};
    std::size_t order{};
    auto parse = [](std::string_view argument, std::size_t& value) {
        std::from_chars_result result = std::from_chars(argument.data(), argument.data() + argument.size(), value);
        return result.ec == std::errc{} && result.ptr == argument.data() + argument.size();
    };
    if (!parse(argv[1], cycles) || !parse(argv[2], memory) || !parse(argv[3], order)) { return 2; }
    if (cycles == 0 || memory < 8 || memory % 8 != 0 || order > 2) { return 2; }
    if (order != 1) { mixed_bulk_workload< false >::run(cycles, memory, order == 2); return 0; }
    mixed_bulk_workload< true >::run(cycles, memory, order == 2);
    return 0;
}
