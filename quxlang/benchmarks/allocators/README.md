# Allocator benchmarks

## mimalloc configuration

On macOS the existing fixed-size, lifetime, and array runners build mimalloc with compiler thread-local storage for the
thread heap and with `pthread_self()` for the thread identifier. The default
macOS configuration of mimalloc instead reads the thread register directly and
uses two unassigned thread-specific slots of libpthread, which are private
implementation details of the operating system. The runners define
`MI_TLS_MODEL_THREAD_LOCAL`, `MI_USE_BUILTIN_THREAD_POINTER`, and a
`__builtin_thread_pointer()` macro that expands to `pthread_self()`, so the
comparison uses documented operating system interfaces only.

The mixed bulk runner measures both the default mimalloc configuration and this
documented-interface configuration. Its primary comparison uses default mimalloc.

## Mixed-size bulk allocation

The `run_mixed_bulk.py` runner allocates an entire live-byte budget with the fixed
sequence 8, 16, 32, 64, and 128 B in every iteration. Each call site supplies a
compile-time allocation count, and each size class has a separate pointer array.
A final partial sequence fills the exact byte budget. All allocations complete
before FIFO or LIFO release begins. LIFO reverses both the iterations and the
operations within each iteration.

```sh
python3 quxlang/benchmarks/allocators/run_mixed_bulk.py \
  --mimalloc-source misc/build/sources/mimalloc \
  --memory-mib 2048 --cycles 1 --repetitions 3
```

Both implementations write one 64-bit identity through an opaque procedure on
allocation and read it into a checksum on release. Pointer-array initialization
occurs before timing. Three timer reads delimit each complete pass. Reported
averages include the first pass, including initial object page faults. Each
sample runs in a fresh process; the default is one pass without calibration.
The `--cycles` option explicitly requests repeated passes within each sample.

The runner validates the exact byte total, per-class counts, and payload checksum
on small budgets and every measured run. Artifacts include `builds.json`,
`results.json`, `results.csv`, and `REPORT.md` under
`tmp/allocator-comparison-out/mixed-bulk`. Build provenance records Release mode,
default Quxlang steppings, source hashes, and executable hashes.

### Controlled allocator experiments

`benchmark_region_workloads.py` compares the current region drain, direct
same-region runs without the preliminary scan or grouping, and one-, two-, and
four-region mask accumulators. Its `prepare` stage accepts a completed mixed-bulk
build through `--baseline` and an empty output directory through `--work`.
The copied bundles produce `bulk`, `lifetimes`, and `mixed` executables with
Release optimization. Each bundle is built separately using the compiler recorded
in the baseline manifest. The `cpp` stage builds the matched mimalloc executables
and generates the shared mixed-operation input sequence.

The `random` stage shuffles each bulk pointer array independently using
Fisher-Yates and a shared xorshift64 stream seeded with 20261211. The executable
selects this behavior with order 2. Shuffling occurs outside both timed phases;
the free loop retains its fixed sequence of size-specific calls. A fingerprint
records every selected shuffle index and is checked across implementations.

The `other` stage measures immediate allocation/free pairs, a rolling live set,
repeated FIFO batches, and mixed-size random slot updates. Both measurement
stages retain three fresh-process samples, including the first pass, without
calibration. The `report` stage produces graphs and a table. Bulk results use
nanoseconds per free; other results use total workload time divided by the
number of allocation and free operations.

`profile_mixed_bulk.py` copies the sources recorded in a completed bulk build
into an experiment directory. Its `prepare`, `build`, and `measure` stages take
`--baseline` and `--work-dir` arguments. Preparation writes `experiment.patch`
for each variant; builds use the compiler and flags from the baseline manifest.

The variants omit the region pre-scan and grouping, increase the transfer budget,
or collect allocator diagnostics. These are allocator experiments. The optional
`no_payload_read` controls remove the benchmark checksum reads from both language
implementations. These are benchmark changes, and their results measure a
different workload. The experiment runner includes the first pass in accumulated
timings and uses repeated passes for its three-second minimum phase duration.
The primary fixed-sequence runner above defaults to one complete pass.

The plotting scripts that classify sampled instruction addresses are specific to
the executable used to collect those samples. Rebuilt executables require new
address mappings. Sample-weighted estimates do not measure individual instruction
latency.

## Bulk allocation and recursive deallocation

The `run_bulk_lifetimes.py` runner compares Quxlang and C++ with mimalloc on a
single-threaded connected-node workload. Each cycle constructs a balanced binary
tree containing exactly `floor(memory_budget / node_size)` separately allocated
nodes. No node is freed during construction. The subsequent postorder traversal
recursively deletes the complete tree. Balanced subtrees keep recursion depth
logarithmic in the node count.

The following command measures a 16 GiB live-node target with 64-byte, 1 KiB,
and 8 KiB nodes:

```sh
python3 quxlang/benchmarks/allocators/run_bulk_lifetimes.py \
  --mimalloc-source misc/build/sources/mimalloc \
  --memory-mib 16384 --sizes 64 1024 8192
```

The budget includes child pointers and payload within live node objects.
Allocator metadata, retained free allocations, and other process memory remain
outside that budget. The target is not an RSS limit. Supported node sizes are
32, 64, 256, 1024, 4096, and 8192 bytes. The runner requires a supported 64-bit
native host.

Both implementations zero-initialize each node before assigning its children
and payload identities. Each node receives a consecutive identity through
opaque writes at 4096-byte payload intervals and at the final payload word.
Recursive deletion reads the same
words and returns their checksum and the number of deleted nodes. The runner
verifies both values against an independent arithmetic reference. Small
verification cases include incomplete trees and budgets with trailing bytes.

Allocation and deallocation have separate timers. Allocation includes node
construction, linking, and payload writes. Deallocation includes traversal,
checksum accumulation, and deletion. Each executable starts with its allocator's
initial state; first-use costs are included. Calibration increases the number
of complete build-and-destroy cycles, rather than the peak live-node target.
Every recorded sample contains at least three seconds of accumulated allocation
work and three seconds of accumulated deallocation work. Implementations use
identical cycle counts, interleaved execution, and three repetitions by default.

The default output directory is `tmp/allocator-comparison-out/bulk-lifetimes`.
Its `results.json` records phase samples, median phase and total seconds per
cycle, calibration history, checksums, build commands, and source and executable
hashes. The `--build-only` option compiles both implementations without running
the workload. The `--memory-mib`, `--cycles`, `--repetitions`, and `--min-seconds`
options control the workload and measurement duration.

## Bulk insertion into balanced trees

The `bulk_balanced_trees` benchmark compares Quxlang and C++ with mimalloc on a
single-threaded ordered-container workload. Each cycle inserts
`floor(memory_budget / node_size)` separately allocated nodes into a
height-balanced binary search tree and then releases the complete tree in
postorder. The sources are `modules/main/sources/bulk_balanced_trees.qxs` and
`bulk_balanced_trees.cpp`. The repository does not yet provide a runner for this
benchmark.

Keys are distinct 64-bit values derived from the insertion index through a
bijective mixing function. Insertion order therefore determines allocation
order, and key order determines release order. Consecutive releases address
allocations that were made at unrelated times, which is the release pattern of
an ordered container that is destroyed after random insertions.

Both implementations use the same recursive insertion with single and double
rotations, so both construct identical trees. Each node receives its insertion
identity in its final payload word through an opaque write. The release reads
that word into a checksum. Supported node sizes are 48, 64, 128, and 256 bytes;
a node holds two child pointers, the key, the subtree height, and payload words.

The Quxlang benchmark accepts `--n`, `--size`, and `--memory`; the C++ program
accepts the same three values as positional arguments and requires
`-DUSE_MIMALLOC` for the mimalloc build. Each program prints accumulated
insertion ticks, accumulated release ticks, the timer frequency, the checksum,
the number of released nodes, and the height of the final tree. Equal
checksums, node counts, and heights establish that both implementations
performed the same work. Insertion time is dominated by the search path of each
insertion, so the release phase is the allocator-sensitive measurement.

## Runtime-sized arrays

The `run_dynamic_arrays.py` runner compares Quxlang and C++ with mimalloc on
single-threaded arrays of 64-bit words whose element count is known only at
run time. Quxlang allocates through `DEFAULT_ALLOCATOR#(U64)::MULTI_ALLOC` and
`MULTI_DEALLOC`; C++ allocates through `std::allocator` with sized
deallocation. Every allocation therefore passes through the allocator's
runtime size dispatch instead of a size class selected at compile time.

```sh
python3 quxlang/benchmarks/allocators/run_dynamic_arrays.py \
  --mimalloc-source misc/build/sources/mimalloc \
  --sizes 64 1024 8192 16384 65536 1048576
```

Each size is a maximum array size in bytes and is a power of two from 16 bytes
to 1 GiB. Sizes above the largest slab size class measure the direct-mapping
path. The runner provides three patterns:

- `fixed` retains a rolling window of arrays that all have the maximum size.
  The difference from the equal-size case of `run_lifetimes.py` is the cost of
  runtime size dispatch.
- `random` retains a rolling window of arrays whose element counts have a
  uniformly distributed binary magnitude up to the maximum size. Consecutive
  allocations select different size classes.
- `growth` repeats the capacity sequence of an appended array. Each step
  allocates twice the previous capacity and releases the previous array, from
  one element to the maximum size. Element copying is excluded, so the result
  isolates allocator cost.

Arrays are not initialized. Each array receives its sequence number in its
first and last elements through opaque writes, and both elements contribute to
a checksum at release. The runner requires equal checksums from both
implementations. Window storage is created outside timing. The work count is
allocations for `fixed` and `random` and complete growth sequences for
`growth`; `results.json` records median nanoseconds per unit of work.

The default output directory is `tmp/allocator-comparison-out/dynamic-arrays`.
The `--windows`, `--patterns`, `--operations`, `--repetitions`, and
`--min-seconds` options control the workload and measurement duration.
