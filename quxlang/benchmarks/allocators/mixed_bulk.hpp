#ifndef QUXLANG_BENCHMARK_ALLOCATORS_MIXED_BULK_HPP
#define QUXLANG_BENCHMARK_ALLOCATORS_MIXED_BULK_HPP

#include "barriers.h"

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

/** Stores one pointer array per compile-time allocation size. */
struct mixed_bulk_schedule
{
    std::array< std::vector< std::uint64_t* >, 5 > pointers;
    std::array< std::size_t, 5 > class_counts{};
    std::size_t groups;
    std::size_t count = 0;
    std::size_t bytes;
    std::uint64_t fingerprint = UINT64_C(14695981039346656037);

    /** Sizes the pointer arrays for full 248-byte groups and the exact byte remainder. */
    explicit mixed_bulk_schedule(std::size_t memory) : groups(memory / 248), bytes(memory)
    {
        std::size_t remainder = memory % 248;
        for (std::size_t level = 0; level < 5; ++level)
        {
            class_counts[level] = groups + ((remainder & (std::size_t{8} << level)) != 0);
            pointers[level].resize(class_counts[level]);
            count += class_counts[level];
            fingerprint = (fingerprint ^ class_counts[level]) * UINT64_C(1099511628211);
        }
    }

    /** Shuffles each size class independently using the shared xorshift64 Fisher-Yates sequence. */
    void randomize()
    {
        std::uint64_t state = UINT64_C(20261211);
        for (std::size_t level = 0; level < pointers.size(); ++level)
        {
            for (std::size_t remaining = class_counts[level]; remaining > 1;)
            {
                state ^= state << 13;
                state ^= state >> 7;
                state ^= state << 17;
                std::size_t selected = state % remaining;
                --remaining;
                std::uint64_t* saved = pointers[level][remaining];
                pointers[level][remaining] = pointers[level][selected];
                pointers[level][selected] = saved;
                fingerprint = (fingerprint ^ selected) * UINT64_C(1099511628211);
            }
        }
    }
};

/** Allocates the entire mixed-size live set before releasing any allocation. */
template < bool Reverse >
struct mixed_bulk_workload
{
    /** Times both phases, including the first pass, and validates payload identities. */
    static void run(std::size_t cycles, std::size_t memory, bool random_order)
    {
        mixed_bulk_schedule schedule(memory);
        std::size_t count = schedule.count;
        std::uint64_t allocation_ticks = 0;
        std::uint64_t release_ticks = 0;
        std::uint64_t first_allocation_ticks = 0;
        std::uint64_t first_release_ticks = 0;
        std::uint64_t checksum = 0;
        for (std::size_t cycle = 0; cycle < cycles; ++cycle)
        {
            std::uint64_t start = ALLOCATION_TICKS();
            for (std::size_t index = 0; index < schedule.groups; ++index)
            {
                {
                    std::uint64_t* pointer = std::allocator< std::uint64_t >().allocate(1);
                    schedule.pointers[0][index] = pointer;
                    ALLOCATION_WRITE_WORD(pointer, index * 5 + 1);
                }
                {
                    std::uint64_t* pointer = std::allocator< std::uint64_t >().allocate(2);
                    schedule.pointers[1][index] = pointer;
                    ALLOCATION_WRITE_WORD(pointer, index * 5 + 2);
                }
                {
                    std::uint64_t* pointer = std::allocator< std::uint64_t >().allocate(4);
                    schedule.pointers[2][index] = pointer;
                    ALLOCATION_WRITE_WORD(pointer, index * 5 + 3);
                }
                {
                    std::uint64_t* pointer = std::allocator< std::uint64_t >().allocate(8);
                    schedule.pointers[3][index] = pointer;
                    ALLOCATION_WRITE_WORD(pointer, index * 5 + 4);
                }
                {
                    std::uint64_t* pointer = std::allocator< std::uint64_t >().allocate(16);
                    schedule.pointers[4][index] = pointer;
                    ALLOCATION_WRITE_WORD(pointer, index * 5 + 5);
                }
            }
            std::size_t identity = schedule.groups * 5;
            if (schedule.class_counts[0] > schedule.groups)
            {
                {
                    std::uint64_t* pointer = std::allocator< std::uint64_t >().allocate(1);
                    schedule.pointers[0][schedule.groups] = pointer;
                    ALLOCATION_WRITE_WORD(pointer, ++identity);
                }
            }
            if (schedule.class_counts[1] > schedule.groups)
            {
                {
                    std::uint64_t* pointer = std::allocator< std::uint64_t >().allocate(2);
                    schedule.pointers[1][schedule.groups] = pointer;
                    ALLOCATION_WRITE_WORD(pointer, ++identity);
                }
            }
            if (schedule.class_counts[2] > schedule.groups)
            {
                {
                    std::uint64_t* pointer = std::allocator< std::uint64_t >().allocate(4);
                    schedule.pointers[2][schedule.groups] = pointer;
                    ALLOCATION_WRITE_WORD(pointer, ++identity);
                }
            }
            if (schedule.class_counts[3] > schedule.groups)
            {
                {
                    std::uint64_t* pointer = std::allocator< std::uint64_t >().allocate(8);
                    schedule.pointers[3][schedule.groups] = pointer;
                    ALLOCATION_WRITE_WORD(pointer, ++identity);
                }
            }
            if (schedule.class_counts[4] > schedule.groups)
            {
                {
                    std::uint64_t* pointer = std::allocator< std::uint64_t >().allocate(16);
                    schedule.pointers[4][schedule.groups] = pointer;
                    ALLOCATION_WRITE_WORD(pointer, ++identity);
                }
            }
            std::uint64_t allocated = ALLOCATION_TICKS();
            std::uint64_t release_start = allocated;
            if (random_order)
            {
                schedule.randomize();
                release_start = ALLOCATION_TICKS();
            }
            if constexpr (Reverse)
            {
                if (schedule.class_counts[4] > schedule.groups)
                {
                    std::uint64_t* pointer = schedule.pointers[4][schedule.groups];
                    checksum += pointer[0];
                    std::allocator< std::uint64_t >().deallocate(pointer, 16);
                }
                if (schedule.class_counts[3] > schedule.groups)
                {
                    std::uint64_t* pointer = schedule.pointers[3][schedule.groups];
                    checksum += pointer[0];
                    std::allocator< std::uint64_t >().deallocate(pointer, 8);
                }
                if (schedule.class_counts[2] > schedule.groups)
                {
                    std::uint64_t* pointer = schedule.pointers[2][schedule.groups];
                    checksum += pointer[0];
                    std::allocator< std::uint64_t >().deallocate(pointer, 4);
                }
                if (schedule.class_counts[1] > schedule.groups)
                {
                    std::uint64_t* pointer = schedule.pointers[1][schedule.groups];
                    checksum += pointer[0];
                    std::allocator< std::uint64_t >().deallocate(pointer, 2);
                }
                if (schedule.class_counts[0] > schedule.groups)
                {
                    std::uint64_t* pointer = schedule.pointers[0][schedule.groups];
                    checksum += pointer[0];
                    std::allocator< std::uint64_t >().deallocate(pointer, 1);
                }
                for (std::size_t remaining = schedule.groups; remaining > 0;)
                {
                    --remaining;
                    {
                        std::uint64_t* pointer = schedule.pointers[4][remaining];
                        checksum += pointer[0];
                        std::allocator< std::uint64_t >().deallocate(pointer, 16);
                    }
                    {
                        std::uint64_t* pointer = schedule.pointers[3][remaining];
                        checksum += pointer[0];
                        std::allocator< std::uint64_t >().deallocate(pointer, 8);
                    }
                    {
                        std::uint64_t* pointer = schedule.pointers[2][remaining];
                        checksum += pointer[0];
                        std::allocator< std::uint64_t >().deallocate(pointer, 4);
                    }
                    {
                        std::uint64_t* pointer = schedule.pointers[1][remaining];
                        checksum += pointer[0];
                        std::allocator< std::uint64_t >().deallocate(pointer, 2);
                    }
                    {
                        std::uint64_t* pointer = schedule.pointers[0][remaining];
                        checksum += pointer[0];
                        std::allocator< std::uint64_t >().deallocate(pointer, 1);
                    }
                }
            }
            else
            {
                for (std::size_t index = 0; index < schedule.groups; ++index)
                {
                    {
                        std::uint64_t* pointer = schedule.pointers[0][index];
                        checksum += pointer[0];
                        std::allocator< std::uint64_t >().deallocate(pointer, 1);
                    }
                    {
                        std::uint64_t* pointer = schedule.pointers[1][index];
                        checksum += pointer[0];
                        std::allocator< std::uint64_t >().deallocate(pointer, 2);
                    }
                    {
                        std::uint64_t* pointer = schedule.pointers[2][index];
                        checksum += pointer[0];
                        std::allocator< std::uint64_t >().deallocate(pointer, 4);
                    }
                    {
                        std::uint64_t* pointer = schedule.pointers[3][index];
                        checksum += pointer[0];
                        std::allocator< std::uint64_t >().deallocate(pointer, 8);
                    }
                    {
                        std::uint64_t* pointer = schedule.pointers[4][index];
                        checksum += pointer[0];
                        std::allocator< std::uint64_t >().deallocate(pointer, 16);
                    }
                }
                if (schedule.class_counts[0] > schedule.groups)
                {
                    std::uint64_t* pointer = schedule.pointers[0][schedule.groups];
                    checksum += pointer[0];
                    std::allocator< std::uint64_t >().deallocate(pointer, 1);
                }
                if (schedule.class_counts[1] > schedule.groups)
                {
                    std::uint64_t* pointer = schedule.pointers[1][schedule.groups];
                    checksum += pointer[0];
                    std::allocator< std::uint64_t >().deallocate(pointer, 2);
                }
                if (schedule.class_counts[2] > schedule.groups)
                {
                    std::uint64_t* pointer = schedule.pointers[2][schedule.groups];
                    checksum += pointer[0];
                    std::allocator< std::uint64_t >().deallocate(pointer, 4);
                }
                if (schedule.class_counts[3] > schedule.groups)
                {
                    std::uint64_t* pointer = schedule.pointers[3][schedule.groups];
                    checksum += pointer[0];
                    std::allocator< std::uint64_t >().deallocate(pointer, 8);
                }
                if (schedule.class_counts[4] > schedule.groups)
                {
                    std::uint64_t* pointer = schedule.pointers[4][schedule.groups];
                    checksum += pointer[0];
                    std::allocator< std::uint64_t >().deallocate(pointer, 16);
                }
            }
            std::uint64_t finished = ALLOCATION_TICKS();
            allocation_ticks += allocated - start;
            release_ticks += finished - release_start;
            if (cycle == 0)
            {
                first_allocation_ticks = allocated - start;
                first_release_ticks = finished - release_start;
            }
        }
        std::printf("%" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64
                    " %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64,
                    allocation_ticks, release_ticks, ALLOCATION_FREQUENCY(), checksum,
                    static_cast< std::uint64_t >(cycles * count),
                    static_cast< std::uint64_t >(count),
                    static_cast< std::uint64_t >(schedule.bytes),
                    schedule.fingerprint, first_allocation_ticks, first_release_ticks);
        for (std::size_t class_count : schedule.class_counts)
        {
            std::printf(" %" PRIu64, static_cast< std::uint64_t >(class_count));
        }
        std::printf("\n");
    }
};


#endif
