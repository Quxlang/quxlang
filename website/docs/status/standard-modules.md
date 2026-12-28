# Standard Modules

The standard modules are ordinary Quxlang source modules. The compiler
contains no built-in library; each source bundle supplies its own copy of the
modules and maps them in `qxcbuild.yml`. The authoritative copy resides in the
test bundle at `quxlang/tests/testdata/testbundle/modules`.

!!! warning "No compatibility guarantee"
    The design of the standard modules is not final. Names, signatures,
    module boundaries, and platform coverage can change in any revision, and
    no compatibility guarantee applies to any declaration in these modules.

The [Standard Modules](../standard-modules/index.md) section documents the
interfaces. This page records only the platform availability of each
facility. Availability is derived from the `INCLUDE_IF` conditions,
`STATIC_IF` selections, `COMPILATION_ERROR` statements, and `UNIMPLEMENTED`
statements in the module sources.

## Modules

| Logical module | Source directory | Role | Status |
| --- | --- | --- | --- |
| `std` | `std` | Containers, strings, algorithms, formatting, smart pointers, threads, synchronization, coroutine support | Implemented; platform-dependent facilities are listed below |
| [`io`](../standard-modules/io/index.md) | `io` | Byte streams, UTF-8, paths, files, mappings, locks, terminal dimensions and asynchronous I/O | In-memory byte streams on all test bundle targets. Native operations depend on the target. |
| [`process`](../standard-modules/process/index.md) | `process` | Arguments, read-only environment access, process information, subprocesses and pipes | Linux, macOS, FreeBSD, OpenBSD and Windows |
| [`base64`](../standard-modules/base64/index.md) | `base64` | Standard and URL-safe Base64 | All test bundle targets |
| [`random`](../standard-modules/random/index.md) | `random` | Seeded pseudorandom generators and distributions | All test bundle targets |
| [`uuid`](../standard-modules/uuid/index.md) | `uuid` | UUID text and binary conversion and v4 and v7 creation | Operating-system entropy on Linux, macOS, FreeBSD, OpenBSD and Windows |
| [`uri`](../standard-modules/uri/index.md) | `uri` | Generic URI references, resolution and escaping | All test bundle targets |
| [`cli`](../standard-modules/cli/index.md) | `cli` | Typed command-line parsing and help text | All test bundle targets |
| [`csv`](../standard-modules/csv/index.md) | `csv` | Streaming delimited records | All test bundle targets |
| [`unicode`](../standard-modules/unicode/index.md) | `unicode` | Unicode 18.0.0 data, normalization, case mapping and segmentation | All test bundle targets |
| [`time`](../standard-modules/time/index.md) | `time` | Clocks, calendars, durations and TZif conversion | Portable calendar and zone calculations. Native clocks on Linux, macOS, FreeBSD, OpenBSD and Windows. |
| [`toml`](../standard-modules/toml/index.md) | `toml` | Typed configuration document parsing and serialization | All test bundle targets |
| [`terminal`](../standard-modules/terminal/index.md) | `terminal` | Terminal modes, key decoding and style sequences | Portable encoding and decoding. Native modes on Linux, macOS, FreeBSD, OpenBSD and Windows |
| [`compress`](../standard-modules/compress/index.md) | `compress` | DEFLATE, gzip and zlib codecs, CRC-32 checksums | Fixed Huffman encoding and stored, fixed and dynamic Huffman block decoding on all test bundle targets |
| [`archive`](../standard-modules/archive/index.md) | `archive` | In-memory ar, tar, tar.gz, CPIO, ZIP, DEB and RPM readers and writers | Format support and limits are listed in the module reference |
| [`png`](../standard-modules/png/index.md) | `png` | PNG encoding | Eight-bit RGB and RGBA |
| [`dynamic`](../standard-modules/dynamic/index.md) | `dynamic` | ELF64 inspection and loading | Experimental. Native loading requires static Linux ARM64 or x86-64. |
| [`xdl`](../standard-modules/xdl/index.md) | `xdl` | External driver loading and glibc ABI subset | Experimental on static Linux ARM64 and x86-64 |
| `net` | `net` | IP addresses, TCP and UDP sockets | Target-restricted to Linux, FreeBSD, OpenBSD, macOS, and Windows |
| [`crypto`](../standard-modules/crypto/index.md) | `crypto` | Cryptographic primitives and credentials | Experimental. Randomness uses Linux, FreeBSD, OpenBSD, macOS and Windows system interfaces. |
| [`tls`](../standard-modules/tls/index.md) | `tls` | TLS 1.3 server | Experimental on native socket targets |
| [`quic`](../standard-modules/quic/index.md) | `quic` | QUIC v1 server | Experimental on native socket targets |
| [`http`](../standard-modules/http/index.md) | `http` | HTTP/1.1, HTTP/2 and HTTP/3 servers | Experimental on native socket targets |
| [`protobuf`](../standard-modules/protobuf/index.md) | `protobuf` | Protocol Buffers wire encoding and decoding | In-memory wire operations on all test bundle targets |
| [`grpc`](../standard-modules/grpc/index.md) | `grpc` | Unary requests and responses over HTTP/2 | Experimental on native socket targets |
| [`json`](../standard-modules/json/index.md) | `json` | Document and writer | UTF-8 JSON |
| [`xml`](../standard-modules/xml/index.md) | `xml` | Reader and writer | UTF-8 XML 1.0 subset |
| `posix` | `posix` | Declarations of POSIX threading procedures | FreeBSD, OpenBSD, macOS and Linux x64 with the `glibc` environment |
| `system` | `system` | Operating-system call interfaces | Target-restricted; one namespace for each operating system |
| `RUNTIME` | `runtime` | Program startup, allocation, exception unwinding, thread runtime, CPU detection, unit-test and benchmark drivers | Implemented for every target in the test bundle |

Every target of the test bundle maps these modules.

The column headings in the tables below use the following abbreviations for
target groups: **Linux** denotes every Linux target; **Linux static** and
**Linux glibc** denote the Linux environments `static` and `glibc`;
**JVM** denotes the experimental Cortado backend, which the test bundle does
not build.

## Module `std`

### Facilities with platform-dependent availability

| Facility | Linux | macOS | FreeBSD and OpenBSD | Windows | JVM | Behavior on other targets |
| --- | --- | --- | --- | --- | --- | --- |
| `std::thread` | Linux static and Linux glibc | Yes | Yes | Yes | No | Compilation fails with `std::thread is not supported on this target.` |
| `std::thin_mutex` | Yes | Yes | Yes | Yes | No | The operations reach `UNIMPLEMENTED`. |
| `std::ordering_mutex` | Linux static and Linux glibc on x64 | Yes | Yes | x64 | No | The operations reach `UNIMPLEMENTED`. |
| `std::condition_variable` | Yes | Yes | Yes | Yes | No | The operations reach `UNIMPLEMENTED`. |
| `std::latch`, `std::barrier` and `std::reader_writer_mutex` | Yes | Yes | Yes | Yes | No | The types require runtime wait and wake operations. |
| `std::semaphore` | Yes | Yes | Yes | Yes | No | The operations reach `UNIMPLEMENTED`. |
| `std::thread_pool_cort_runtime` and thread-pool coroutine launch | Where `std::thread` is available | Yes | Yes | Yes | No | The runtime stores `std::thread` workers. |
| `std::java_string_from_string`, `std::string_from_java_string` | No | No | No | No | Yes | The declarations do not exist. |

The compilation errors in this table use `COMPILATION_ERROR ON_LOWER`. The
error is reported when a program reaches the function during lowering, and a
program that does not call the function compiles.

`std::thread` uses a different mechanism on each platform.

| Platform | Mechanism |
| --- | --- |
| Linux, `static` environment | Thread creation in the runtime module without a C library, with architecture-specific entry code for every Linux CPU of the test bundle |
| Linux, `glibc` environment | `pthread_create` and `pthread_join` with symbol version `GLIBC_2.34` |
| FreeBSD | `pthread_create` and `pthread_join` from `libthr` |
| OpenBSD | `pthread_create` and `pthread_join` from `libpthread` |
| macOS | `pthread_create` and `pthread_join` from `/usr/lib/libSystem.B.dylib` |
| Windows | `CreateThread`, through `system::windows::create_thread` |

`std::ordering_mutex` uses `std::thin_mutex` on FreeBSD, OpenBSD and Linux with
the `static` environment. Other platforms use a native mutex. The native mutex
storage is declared for x64 only on Linux with `glibc` and on Windows, and for
x64 and ARM64 on macOS.

### Portable facilities

The following `std` facilities are available on targets that provide their
dependencies. Individual operations can require a concrete object layout
or support for exceptions.

| Area | Source files |
| --- | --- |
| Algorithms | `algorithm_buffered.qxs`, `algorithm_iterators.qxs`, `algorithm_numeric.qxs`, `algorithm_ordering.qxs`, `algorithm_ranges.qxs`, `algorithm_search.qxs`, `algorithm_transfer.qxs` |
| Sequences | `dynarr.qxs`, `inline_dynarr.qxs`, `span.qxs`, `bitset.qxs`, `priority_queue.qxs`, `ring_buffer.qxs`, `list.qxs`, `geometric_array.qxs`, `cord.qxs`, `synchronized_pointer_queue.qxs` |
| Associative containers | `avl_tree.qxs`, `ordered_containers.qxs`, `hadix_map.qxs`, `unordered_set.qxs`, `flat_containers.qxs`, `default_hasher.qxs` |
| Text | `string_view.qxs`, `ascii.qxs`, `format.qxs`, `byte_regex.qxs` |
| Numbers | `big_integer.qxs`, `math.qxs`, `integer.qxs`, `floating.qxs`, `exponential.qxs`, `trigonometry.qxs`, `parse.qxs`, `parse_float.qxs` |
| Ownership and optional values | `optional.qxs`, `unique_ptr.qxs`, `shared_ptr.qxs`, `container_error.qxs` |
| Coroutine support | `coroutine.qxs`, `cpp_coroutine.qxs`, `future.qxs`, `thread_pool_coroutine.qxs` |

The absence of a target condition does not establish correct behavior on the
Cortado backend. Tests of containers, `std::cord`, `std::big_integer`,
`std::byte_regex`, shared pointers, and the AVL tree carry annotations that
mark them as broken on a JVM target; see
[Known Issues](known-issues.md#tests-annotated-for-the-cortado-backend).

## Module `io`

| Facility | Linux | macOS | FreeBSD and OpenBSD | Windows | JVM |
| --- | --- | --- | --- | --- | --- |
| [`io::print`, `io::println`, `io::printf`, `io::printfln`](../standard-modules/io/print.md) | Yes | Yes | Yes | Yes | Yes |
| [`io::eprint`, `io::eprintln`, `io::eprintf`, `io::eprintfln`](../standard-modules/io/print.md) | Yes | Yes | Yes | Yes | Yes |
| [`io::mapped_region`, `io::file_lock`, `io::range_lock`, `io::read_scattered`, `io::write_gathered`](../standard-modules/io/mappings.md) | Yes | Yes | Yes | Yes | No |
| [`io::is_terminal`, `io::terminal_size`](../standard-modules/io/buffered-io.md#terminal-detection) | Yes | Yes | Yes | Yes | No |
| [`io::standard_output`, `io::standard_input`, `io::standard_error`](../standard-modules/io/buffered-io.md) | Yes | Yes | Yes | Yes | No |
| `io::file_ref`, `io::file` (synchronous read, write, close) | Yes | Yes | Yes | Yes | Yes |
| `io::open_read`, `io::open_read_write`, `io::open_replace` | Yes | Yes | Yes | Yes | Yes |
| `io::runtime_pool`, `io::timer_queue` | Yes | Yes | Yes | Yes | No |
| [Lexical paths](../standard-modules/io/filesystem.md#path-types) and `io::create_temporary_path` | Yes | Yes | Yes | Yes | Yes |
| `io::open_create_new`, `io::open_append` | Yes | Yes | Yes | Yes | No |
| [Metadata, directory operations, hard links, renames and whole-file transfers](../standard-modules/io/filesystem-operations.md) | Yes | Yes | Yes | Yes | No |
| [Synchronous and asynchronous directory iterators](../standard-modules/io/directory-iterators.md) | Yes | Yes | Yes | Yes | No |
| `io::create_symbolic_link`, `io::read_symbolic_link`, `io::set_permissions` | Yes | Yes | Yes | No | No |
| [Descriptor metadata, truncation and synchronization](../standard-modules/io/filesystem-operations.md#descriptor-operations) | Yes | Yes | Yes | Yes | No |
| `io::io_descriptor_ref` | Yes | Yes | Yes | Yes | No |
| Asynchronous `read_bytes` and `write_bytes` members of `io::file` | Yes | Yes | Yes | Yes | No |
| [`io::async_runtime`](../standard-modules/io/async-runtime.md) and caller-owned transfers | Yes | Yes | Yes | Yes | No |
| [`io::kqueue_processor`](../standard-modules/io/kqueue-processor.md) | No | Yes | Yes | No | No |
| `io::io_uring_processor` and the `io_uring` submission types | Yes | No | No | No | No |
| `io::epoll_processor` and the `epoll` registration types | Yes | No | No | No | No |
| `io::overlapped_processor` and its handle, request, and completion types | No | No | No | Yes | No |

Windows path-based opening creates a synchronous handle with `CreateFileW`.
Windows programs can also import an overlapped handle. The
`async_runtime` cursor test writes and reads through a synchronous handle,
and its positioned tests use an overlapped handle.

### Asynchronous I/O mechanism

| Platform | Runtime mechanism |
| --- | --- |
| Linux | io_uring when enabled and available, or epoll with positioned file transfers on file workers |
| FreeBSD and OpenBSD | kqueue for readiness and file workers for cursor and positioned transfers |
| macOS | kqueue with native AIO where supported, and file workers for other file transfers |
| Windows | An I/O completion port for overlapped operations and file workers for cursor transfers |

The runtime supports [asynchronous filesystem operations](../standard-modules/io/filesystem-operations.md#asynchronous-execution)
on each native platform. Linux submits supported single requests through
io_uring when the runtime uses rings. A file worker pool performs the remaining
filesystem operations, including directory enumeration and whole-file transfers.

`io::io_uring_processor` and `io::epoll_processor` are available on Linux.
`io::kqueue_processor` is available on FreeBSD, OpenBSD and macOS.
`io::overlapped_processor`
is available on Windows. Each standalone processor
has unit tests on its target. The `io::async_runtime` unit tests cover Linux,
FreeBSD, OpenBSD, macOS and Windows.

## Module `process`

The [argument and environment interfaces](../standard-modules/process/arguments.md) support the native targets below. Raw environment addresses are available on Unix targets. The JVM supports `process::arguments::count` and `process::arguments::at`.

The [`process` module](../standard-modules/process/index.md) defines
`process::supported` for every target. The constant is true for the systems
below. Launch and asynchronous waits require the corresponding facilities.

| Target | Launch, inheritance and notification |
| --- | --- |
| Linux, including static targets | The launcher uses `CLONE_PIDFD`, `dup3` and [`close_range`](https://man7.org/linux/man-pages/man2/close_range.2.html). Linux 5.9 or later supplies these facilities. The launcher fails if it cannot isolate the descriptors. Wait and signal operations use the process descriptor. The runtime selects epoll or io_uring. |
| macOS | `posix_spawn` uses `POSIX_SPAWN_CLOEXEC_DEFAULT` and explicit duplication actions. A private kqueue receives the exit event. |
| FreeBSD | `posix_spawn` requires the directory and close-from file actions available in FreeBSD 14. A private kqueue receives the exit event. |
| OpenBSD | The child uses `fork`, `closefrom` and `execve` with an error-report pipe. The runtime uses kqueue. Parent-side writers use a one-way local socket pair to preserve notification when the last reader closes a full stream. |
| Windows | `CreateProcessW` receives an [explicit handle list](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-updateprocthreadattribute). Parent endpoints use overlapped named pipes. Asynchronous waits require [wait completion packets](https://learn.microsoft.com/en-us/windows/win32/devnotes/ntassociatewaitcompletionpacket). |

On Unix, the child changes directory before it resolves a relative executable
path. Arguments are byte strings. Process-control errors carry positive error
numbers. The `terminate` and `kill` calls send `SIGTERM` and `SIGKILL`,
respectively. The module requires normal child collection semantics.
Automatic reaping and competing wait calls prevent reliable collection.

On Windows, `CreateProcessW` resolves the executable path in the launching
process. The module converts UTF-8 to UTF-16, quotes arguments according to
the C runtime grammar and sorts environment names in case-insensitive ordinal
order. Programs with other command-line parsers can interpret quotes
differently. Process-control errors carry Windows error codes.
Both termination calls use `TerminateProcess`. The requested exit codes
are 15 for `terminate` and 9 for `kill`. The status stores the signed
32-bit representation of the exit code and a zero signal. Each asynchronous
pipe endpoint remains associated with its first completion port.

On macOS and Windows, external launchers that inherit all open resources
can capture temporary descriptors or handles. Such launchers require
inheritance restrictions or application-level synchronization.

## Module `net`

The `net` module provides socket transport on Linux, FreeBSD, OpenBSD, macOS, and Windows.
Socket operations use the native backend selected by the runtime.

| Facility | Linux | macOS | FreeBSD and OpenBSD | Windows | JVM |
| --- | --- | --- | --- | --- | --- |
| `net::ipv4_address`, `net::ipv6_address`, `net::ip_address`, `net::endpoint`, `net::error` | Yes | Yes | Yes | Yes | The declarations exist. Socket operations are unavailable. |
| `net::tcp_connection`, `net::tcp_listener`, `net::udp_session` | Yes | Yes | Yes | Yes | No |
| Asynchronous TCP and UDP socket operations through `io::async_runtime` | Yes (`io_uring` or `epoll`) | Yes (`kqueue` readiness) | Yes (`kqueue` readiness) | Yes (overlapped I/O on the runtime's completion port) | No |

The socket tests in `main_test_net_sockets.qxs` carry no target condition and
are part of the unit-test suite of every target in the test bundle.

## Supporting modules

### Module `posix`

| Declarations | Availability |
| --- | --- |
| `native_mutex_storage` and the `pthread_mutex_*` procedures | macOS on x64 and ARM64; Linux x64 with the `glibc` environment |
| `native_condition_storage` and the `pthread_cond_*` procedures | macOS on x64 and ARM64 |
| `sched_yield` | FreeBSD, OpenBSD and macOS |

### Module `system`

| Namespace or declaration group | Availability |
| --- | --- |
| `system::linux` (system calls, futex, `futex_waitv`, `epoll`, `io_uring`, sockets, clocks) | Linux |
| `system::freebsd` (libc procedures, kqueue, sockets, clocks) | FreeBSD |
| `system::openbsd` (libc procedures, kqueue, sockets, clocks) | OpenBSD |
| `system::macos` (system interfaces, asynchronous I/O control blocks, sockets, clocks) | macOS |
| `system::windows` (kernel interfaces, sockets, socket extensions) | Windows |
| `system::windows::native_mutex_storage` and the critical-section procedures | Windows x64 |
| Socket address structures | Linux, FreeBSD, OpenBSD and macOS |

### Module `RUNTIME`

The runtime module supplies the declarations that the compiler requires from
`MODULE(RUNTIME)`. The
[Runtime Module Contracts](../reference/runtime-module-contracts.md) reference
specifies the required declarations.

| Facility | Availability |
| --- | --- |
| `PROGRAM_START` | All Linux targets in the test bundle, FreeBSD x64, OpenBSD x64, Windows x64 and macOS ARM64 |
| `CHECK_STACK` stack probe | Windows on x64 |
| Exception unwinder | Every native target of the test bundle |
| CPU capability detectors (`DETECT_*`) | x64 feature and vendor capabilities; x86 vendor attributes; ARM64 capabilities on macOS |
| Address-based waiting and notification | Linux, FreeBSD and OpenBSD support 4-byte values. macOS 14.4 or later supports 4-byte and 8-byte values. Windows supports 1-byte, 2-byte, 4-byte and 8-byte values. Other targets reach `UNIMPLEMENTED` |
| Thread yield | Linux, FreeBSD, OpenBSD, macOS and Windows. Other targets reach `UNIMPLEMENTED` |
| Benchmark clock (`BENCHMARK_CLOCK`) | Linux, FreeBSD, OpenBSD, macOS, Windows, and the JVM. Other targets produce the compilation error `Benchmark timing is unavailable on this target` |
| Command-line arguments of a unit-test suite | Linux, FreeBSD, OpenBSD, macOS, Windows, and the JVM |
| Diagnostic output (`write`) | Linux, FreeBSD, OpenBSD, macOS, Windows, and the JVM. Other targets produce the compilation error `Not implemented` |

The unit-test driver and `process::arguments` share the runtime's native argument
storage. On Windows the runtime converts the parsed command line to UTF-8.

On a JVM target the unit-test driver invokes each test without a `TRY` block.
The driver therefore does not catch an exception that a test throws on that
target.
