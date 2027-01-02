# Standard Modules

Every [test bundle target](targets.md#target-matrix) maps the same 27 public
modules and three supporting modules. A source bundle supplies the module
sources and maps their logical names in [`qxcbuild.yml`](../reference/qxcbuild-file.md#module-mappings).
The source directories below are relative to
`quxlang/tests/testdata/testbundle/modules`.

!!! warning "Version compatibility"
    Standard module interfaces are experimental. Names, signatures, module
    boundaries, and platform support can change between releases. The standard
    modules have no backward compatibility guarantee.

The [Standard Modules Reference](../standard-modules/index.md) specifies
the interfaces. The following tables describe which declarations and
implementations the module sources select for each target. The JVM column
describes source support for [Cortado](backends.md#cortado-backend).
The test bundle has no JVM target.

## Modules

| Logical module | Source directory | Role | Status |
| --- | --- | --- | --- |
| [`std`](../standard-modules/std/index.md) | `std` | Containers, strings, algorithms, formatting, ownership, threads, synchronization and coroutines | [Native thread and synchronization support](#module-std) on all test bundle targets |
| [`time`](../standard-modules/time/index.md) | `time` | Clocks, calendars, durations, deadlines and TZif conversion | [Clock readings and sleep](../standard-modules/time/index.md#native-acquisition-and-sleeping) on every native target. The high-resolution clock uses the raw monotonic clock on Linux and the monotonic clock elsewhere. |
| [`io`](../standard-modules/io/index.md) | `io` | Byte streams, UTF-8, paths, files, mappings, locks, terminal dimensions and asynchronous I/O | In-memory byte streams on all test bundle targets. Native operations depend on the target. |
| [`process`](../standard-modules/process/index.md) | `process` | Arguments, read-only environment access, process information, subprocesses, pipes and pipelines | [Launch and asynchronous wait support](#module-process) on all test bundle targets |
| [`base64`](../standard-modules/base64/index.md) | `base64` | Standard and URL-safe Base64 | All test bundle targets |
| [`random`](../standard-modules/random/index.md) | `random` | Seeded pseudorandom generators and distributions | All test bundle targets |
| [`uuid`](../standard-modules/uuid/index.md) | `uuid` | UUID text and binary conversion and v4 and v7 generation | All targets accept caller-supplied bytes. The zero-argument forms require `crypto::secure_random_supported`, and `v7()` reads the system clock. |
| [`uri`](../standard-modules/uri/index.md) | `uri` | Generic URI references, resolution and escaping | All test bundle targets |
| [`cli`](../standard-modules/cli/index.md) | `cli` | Typed command-line parsing and help text | All test bundle targets |
| [`csv`](../standard-modules/csv/index.md) | `csv` | Streaming delimited records | All test bundle targets |
| [`unicode`](../standard-modules/unicode/index.md) | `unicode` | Unicode 18.0.0 data, normalization, case mapping and segmentation | All test bundle targets |
| [`toml`](../standard-modules/toml/index.md) | `toml` | Typed configuration document parsing and serialization | All test bundle targets |
| [`terminal`](../standard-modules/terminal/index.md) | `terminal` | Terminal modes, key decoding and style sequences | Encoding and decoding are portable. All native targets provide `raw_mode` and `output_mode`. |
| [`compress`](../standard-modules/compress/index.md) | `compress` | DEFLATE, gzip and zlib codecs, CRC-32 checksums | Fixed Huffman encoding and stored, fixed and dynamic Huffman block decoding on all test bundle targets |
| [`archive`](../standard-modules/archive/index.md) | `archive` | In-memory ar, tar, tar.gz, CPIO, ZIP, DEB and RPM readers and writers | All test bundle targets, subject to [entry and size limits](../standard-modules/archive/index.md#entries-and-limits) |
| [`png`](../standard-modules/png/index.md) | `png` | PNG encoding | Eight-bit RGB and RGBA |
| [`dynamic`](../standard-modules/dynamic/index.md) | `dynamic` | Little-endian ELF64 inspection and loading | Experimental. Inspection requires enough address space for the input. `dynamic::supports_loading` is true on static Linux ARM64 and x64. |
| [`xdl`](../standard-modules/xdl/index.md) | `xdl` | External driver loading and glibc ABI subset | Experimental on static Linux ARM64 and x86-64 |
| [`net`](../standard-modules/net/index.md) | `net` | IPv4 and IPv6 addresses, TCP and UDP sockets | [Blocking, future and coroutine operations](#module-net) on all test bundle targets |
| [`crypto`](../standard-modules/crypto/index.md) | `crypto` | Cryptographic primitives and credentials | Experimental. Randomness uses Linux, FreeBSD, OpenBSD, macOS and Windows system interfaces. |
| [`tls`](../standard-modules/tls/index.md) | `tls` | TLS 1.3 server | Experimental on native socket targets |
| [`quic`](../standard-modules/quic/index.md) | `quic` | QUIC v1 server | Experimental on native socket targets |
| [`http`](../standard-modules/http/index.md) | `http` | Routing, HTTP/1.1, HTTP/2, HTTP/3 and WebSocket sessions | Experimental. HTTP/1.1 and HTTP/2 use TCP. HTTP/3 uses QUIC over UDP. |
| [`protobuf`](../standard-modules/protobuf/index.md) | `protobuf` | Protocol Buffers wire encoding and decoding | In-memory wire operations on all test bundle targets |
| [`grpc`](../standard-modules/grpc/index.md) | `grpc` | Unary requests and responses over HTTP/2 | Experimental on native socket targets |
| [`json`](../standard-modules/json/index.md) | `json` | Document and writer | UTF-8 JSON |
| [`xml`](../standard-modules/xml/index.md) | `xml` | Reader and writer | UTF-8 XML 1.0 subset |
| `posix` | `posix` | Declarations of POSIX threading procedures | FreeBSD, OpenBSD, macOS and Linux x64 with the `glibc` environment |
| `system` | `system` | Operating-system interfaces | The [target namespaces](#module-system) expose native declarations. |
| `RUNTIME` | `runtime` | Program startup, allocation, exception unwinding, thread runtime, CPU detection, unit-test and benchmark drivers | Implemented for every target in the test bundle |

The **Linux** column covers the static targets and `linux-x64-glibc`.

## Module `std`

### Facilities with platform-dependent availability

| Facility | Linux | macOS | FreeBSD and OpenBSD | Windows | JVM | Requirements and restrictions |
| --- | --- | --- | --- | --- | --- | --- |
| [`std::thread`](../standard-modules/std/thread.md) | All static targets and x64 glibc | Yes | Yes | Yes | No | Compilation fails with `std::thread is not supported on this target.` |
| `std::thin_mutex` | Yes | Yes | Yes | Yes | No | The operations reach `UNIMPLEMENTED`. |
| `std::ordering_mutex` | All static targets and x64 glibc | Yes | Yes | x64 | No | The operations require native mutex storage or a `thin_mutex` implementation. |
| `std::unfair_mutex` and [`std::thread_safe_map`](../standard-modules/std/thread-safe-map.md) | Yes | Yes | Yes | Yes | No | The map serializes indexed access with the runtime mutex. |
| `std::condition_variable` | Yes | Yes | Yes | Yes | No | The operations reach `UNIMPLEMENTED`. |
| `std::latch`, `std::barrier` and `std::reader_writer_mutex` | Yes | Yes | Yes | Yes | No | The types require runtime wait and wake operations. |
| `std::semaphore` | Yes | Yes | Yes | Yes | No | The operations reach `UNIMPLEMENTED`. |
| [`std::thread_pool_cort_runtime`](../standard-modules/std/thread-pool-coroutine.md) and [`std::task_group`](../reference/thread-pool-coroutines.md#task-groups) with `GO … USING` | Yes | Yes | Yes | Yes | No | The pool requires `std::thread` workers. |
| `std::java_string_from_string`, `std::string_from_java_string` | No | No | No | No | Yes | The declarations do not exist. |

The `std::thread` constructor uses `COMPILATION_ERROR ON_LOWER` on
unsupported targets. The compiler reports the error when lowering reaches
the constructor.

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
storage is declared for x64 on Linux with `glibc` and for
x64 and ARM64 on Windows and macOS.

### Standard facilities by source file

The following files define the principal `std` facilities. Individual
operations can require a concrete object layout, exception handling or the
synchronization primitives listed above.

| Area | Source files |
| --- | --- |
| Algorithms | `algorithm_buffered.qxs`, `algorithm_iterators.qxs`, `algorithm_numeric.qxs`, `algorithm_ordering.qxs`, `algorithm_ranges.qxs`, `algorithm_search.qxs`, `algorithm_transfer.qxs` |
| Sequences | `dynarr.qxs`, `inline_dynarr.qxs`, `span.qxs`, `bitset.qxs`, `deque.qxs`, `priority_queue.qxs`, `ring_buffer.qxs`, `list.qxs`, `geometric_array.qxs`, `cord.qxs`, `synchronized_pointer_queue.qxs` |
| Associative containers | `avl_tree.qxs`, `ordered_containers.qxs`, `hadix_map.qxs`, `unordered_set.qxs`, `flat_containers.qxs`, `default_hasher.qxs` |
| Text | `string.qxs`, `string_view.qxs`, `ascii.qxs`, `format.qxs`, `byte_regex.qxs` |
| Numbers | `big_integer.qxs`, `math.qxs`, `integer.qxs`, `floating.qxs`, `exponential.qxs`, `trigonometry.qxs`, `parse.qxs`, `parse_float.qxs` |
| Ownership and optional values | `optional.qxs`, `unique_ptr.qxs`, `shared_ptr.qxs`, `container_error.qxs` |
| Threads and synchronization | `thread.qxs`, `synchronization.qxs`, `coordination.qxs`, `thread_safe_map.qxs` |
| Coroutine support | `coroutine.qxs`, `cpp_coroutine.qxs`, `coroutine_diagnostics.qxs`, `future.qxs`, `task_group.qxs`, `thread_pool_coroutine.qxs` |

The absence of a target condition does not establish correct behavior on the
Cortado backend. Tests of containers, `std::cord`, `std::big_integer`,
`std::byte_regex`, shared pointers, and the AVL tree carry annotations that
mark them as broken on a JVM target; see
[Known Issues](known-issues.md#tests-annotated-for-the-cortado-backend).

## Module `io`

The [byte streams](../standard-modules/io/byte-streams.md) operate on
in-memory buffers. The [path types](../standard-modules/io/filesystem.md#path-types)
`io::posix_path` and `io::windows_path` apply their respective syntax on
every target. `io::native_path` selects Windows syntax when `OS_IS_WINDOWS`
is true and POSIX syntax otherwise.

| Facility | Linux | macOS | FreeBSD and OpenBSD | Windows | JVM |
| --- | --- | --- | --- | --- | --- |
| [`io::print`, `io::println`, `io::printf`, `io::printfln`](../standard-modules/io/print.md) | Yes | Yes | Yes | Yes | Yes |
| [`io::eprint`, `io::eprintln`, `io::eprintf`, `io::eprintfln`](../standard-modules/io/print.md) | Yes | Yes | Yes | Yes | Yes |
| [`io::mapped_region`, `io::file_lock`, `io::range_lock`, `io::read_scattered`, `io::write_gathered`](../standard-modules/io/mappings.md) | Yes | Yes | Yes | Yes | No |
| [`io::is_terminal`, `io::terminal_size`](../standard-modules/io/buffered-io.md#terminal-detection) | Yes | Yes | Yes | Yes | No |
| [`io::standard_output`, `io::standard_input`, `io::standard_error`](../standard-modules/io/buffered-io.md) | Yes | Yes | Yes | Yes | No |
| `io::file_ref`, `io::file` (synchronous read, write, close) | Yes | Yes | Yes | Yes | Yes |
| `io::open_read`, `io::open_read_write`, `io::open_replace` | Yes | Yes | Yes | Yes | Yes |
| [`io::runtime_pool`, `io::timer_queue`](../standard-modules/io/runtime-services.md) | Yes | Yes | Yes | Yes | No |
| `io::create_temporary_path` | Yes | Yes | Yes | Yes | Yes, with deletion scheduled at JVM exit |
| `io::open_create_new`, `io::open_append` | Yes | Yes | Yes | Yes | No |
| [Metadata, directory operations, hard links, renames and whole-file transfers](../standard-modules/io/filesystem-operations.md) | Yes | Yes | Yes | Yes | No |
| [Synchronous and asynchronous directory iterators](../standard-modules/io/directory-iterators.md) | Yes | Yes | Yes | Yes | No |
| `io::create_symbolic_link`, `io::read_symbolic_link`, `io::set_permissions` | Yes | Yes | Yes | No | No |
| [Descriptor metadata, truncation and synchronization](../standard-modules/io/filesystem-operations.md#descriptor-operations) | Yes | Yes | Yes | Yes | No |
| `io::io_descriptor_ref` | Yes | Yes | Yes | Yes | No |
| [`io::async_runtime`](../standard-modules/io/async-runtime.md) and [`io::async_controller`](../standard-modules/io/async-controller.md) | Yes | Yes | Yes | Yes | No |
| [Asynchronous file calls](../standard-modules/io/async-runtime.md#file-call-interception) and [future-returning transfers](../standard-modules/io/async-runtime.md#byte-transfers) | Yes | Yes | Yes | Yes | No |
| [`io::operation_group`](../standard-modules/io/async-runtime.md#coordinated-failure) for coordinated interruption | Yes | Yes | Yes | Yes | No |
| `io::readiness_wait` | Yes | Yes | Yes | No | No |
| [`io::kqueue_processor`](../standard-modules/io/kqueue-processor.md) | No | Yes | Yes | No | No |
| [`io::kqueue_transfer_request` and `io::kqueue_native_aio_available`](../standard-modules/io/kqueue-processor.md#positioned-file-transfers-on-macos) | No | Yes | No | No | No |
| [`io::io_uring_processor`](../standard-modules/io/io-uring-processor.md) and `io::io_uring_submission_entry` | Yes | No | No | No | No |
| [`io::epoll_processor` and `io::concurrent_epoll_processor`](../standard-modules/io/epoll-processor.md) | Yes | No | No | No | No |
| [`io::overlapped_processor`](../standard-modules/io/overlapped-processor.md) and its handle, request and completion types | No | No | No | Yes | No |

### Asynchronous I/O mechanism

The I/O controller intercepts supported synchronous calls on `io::file` and
`io::file_ref` through `CO_FUNCTUM_CALL`. The runtime also accepts direct
submissions such as `submit_read_bytes` and `submit_write_bytes` that return
futures.

| Platform | Runtime mechanism |
| --- | --- |
| Linux | The runtime attempts to create an io_uring for each worker when [`io::linux_use_io_uring`](../standard-modules/io/index.md#module-options) is enabled. It selects epoll and file workers when the option is disabled, ring setup fails or the kernel lacks current-position support. |
| FreeBSD and OpenBSD | The runtime uses kqueue for readiness and file workers for cursor and positioned transfers. |
| macOS | The runtime uses kqueue for readiness. On Darwin 25 and later it can also receive native AIO completions for positioned transfers. File workers handle cursor transfers and the positioned transfer fallback. |
| Windows | The runtime uses an I/O completion port for overlapped operations and file workers for cursor transfers. Path-based opening creates a synchronous handle. Positioned transfers require an overlapped handle. |

The runtime supports [asynchronous filesystem operations](../standard-modules/io/filesystem-operations.md#asynchronous-execution)
on each native platform. Linux submits supported single requests through
io_uring when the runtime uses rings. A file worker pool performs the remaining
filesystem operations, including directory enumeration and whole-file transfers.

The bundle includes tests of each standalone processor on its target.
Linux tests that require a ring use [conditional skips](known-issues.md#conditional-skips)
when `io::io_uring_available()` reports that ring setup is unavailable.
The runtime checks additional requirements when it selects its driver.

## Module `process`

The [`process` module](../standard-modules/process/index.md) sets
`process::supported` to true on the five native platforms below. They support
argument views, environment lookup and enumeration, subprocesses, pipes and
direct pipelines. [Raw environment access](../standard-modules/process/arguments.md#target-availability)
through `environment::count` and `environment::at` requires a Unix target.
The JVM provides `process::arguments::count` and `process::arguments::at`.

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

The [socket operations](../standard-modules/net/socket-operations.md#platform-implementations)
support blocking calls, futures and coroutines. The asynchronous forms
use the backend that `io::async_runtime` selects.

| Facility | Linux | macOS | FreeBSD and OpenBSD | Windows | JVM |
| --- | --- | --- | --- | --- | --- |
| `net::ipv4_address`, `net::ipv6_address`, `net::ip_address`, `net::endpoint`, `net::error` | Yes | Yes | Yes | Yes | The declarations exist. Socket operations are unavailable. |
| [TCP and UDP owners](../standard-modules/net/socket-owners.md) and [socket references](../standard-modules/net/socket-references.md) | Yes | Yes | Yes | Yes | No |
| Asynchronous TCP and UDP socket operations through `io::async_runtime` | Yes (`io_uring` or `epoll`) | Yes (`kqueue` readiness) | Yes (`kqueue` readiness) | Yes (overlapped I/O on the runtime's completion port) | No |
| [`net::tcp_listener_group`](../standard-modules/net/tcp-listener.md#tcp-listener-groups) and [`net::udp_session_group`](../standard-modules/net/udp-session.md#udp-session-groups) | Multiple queues with `SO_REUSEPORT`, otherwise one queue | One queue | One queue | One queue | No |
| [`net::kqueue_tcp_reader`](../standard-modules/net/socket-references.md#scoped-tcp-reads-on-freebsd-openbsd-and-macos) | No | Yes | Yes | No | No |

Each native suite includes the TCP and UDP round trips in
`main_test_net_sockets.qxs`. The `persistent_reader_handoff` test requires
macOS, FreeBSD or OpenBSD.

## Supporting modules

### Module `posix`

| Declarations | Availability |
| --- | --- |
| `native_mutex_storage` and the `pthread_mutex_*` procedures | macOS on x64 and ARM64, and Linux x64 with the `glibc` environment |
| `native_condition_storage` and the `pthread_cond_*` procedures | macOS on x64 and ARM64 |
| `sched_yield` | FreeBSD, OpenBSD and macOS |

### Module `system`

| Namespace or declaration group | Availability |
| --- | --- |
| `system::native_posix` | This alias selects the Linux, FreeBSD, OpenBSD or macOS bindings for the target. |
| `system::linux` (system calls, futex, `futex_waitv`, `epoll`, `io_uring`, sockets, clocks) | Linux |
| `system::freebsd` (libc procedures, kqueue, sockets, clocks) | FreeBSD |
| `system::openbsd` (libc procedures, kqueue, sockets, clocks) | OpenBSD |
| `system::macos` (system interfaces, asynchronous I/O control blocks, sockets, clocks) | macOS |
| `system::windows` (kernel interfaces, sockets, socket extensions) | Windows |
| `system::windows::native_mutex_storage` and the critical-section procedures | Windows on x64 and ARM64 |

### Module `RUNTIME`

The runtime module supplies the declarations that the compiler requires from
`MODULE(RUNTIME)`. The
[Runtime Module Contracts](../reference/runtime-module-contracts.md) reference
specifies the required declarations.

| Facility | Availability |
| --- | --- |
| `PROGRAM_START` | All Linux targets in the test bundle, FreeBSD x64, OpenBSD x64, Windows on x64 and ARM64, and macOS ARM64 |
| `CHECK_STACK` stack probe | Windows on x64 and ARM64 |
| [Exception unwinder](../reference/exceptions.md#native-frame-lookup) | Every native target uses a sorted frame directory. x64 with SSE4.2 and ARM64 with Advanced SIMD also support an eight-way index. |
| CPU capability detectors (`DETECT_*`) | The runtime detects x64 feature and vendor capabilities and x86 vendor attributes. Linux, Windows and macOS on ARM64 detect Advanced SIMD and AES with polynomial multiplication. macOS provides additional ARM64 detectors. |
| `monotonic_nanoseconds` and `wall_nanoseconds` | Linux, FreeBSD, OpenBSD, macOS and Windows |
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
