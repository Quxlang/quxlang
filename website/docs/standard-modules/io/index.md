# Module `io`

The `io` module provides [byte buffers and views](buffer-ref.md), [in-memory streams and UTF-8 conversion](byte-streams.md), files, descriptors, paths and directory operations. An `io::byte_reader` consumes a byte view. An `io::byte_writer` owns its output and can supply a view of the written bytes to a codec, file or socket.

The [asynchronous runtime](async-runtime.md) schedules coroutines and processes file and socket operations on its selected native backend. The [`net` module](../net/index.md) uses the same runtime for sockets.

Standalone Linux, FreeBSD, OpenBSD, macOS, and Windows processors expose native event dispatch to applications that supply their own scheduling.

The [`process` module](../process/index.md) uses this runtime for subprocess launch, process exit notifications and pipe transfers.

A source file gains access to the module with `IMPORT io;` and names its
declarations with the prefix `io::`.

## Pages

**Resources and filesystem operations**

| Page | Contents |
| --- | --- |
| [`io::print`, `io::println`, `io::printf`, and `io::printfln`](print.md) | Literal and formatted text on standard output and standard error, including `io::eprint` and `io::eprintf`. |
| [`io::buffered_reader`, `io::buffered_writer`, and standard streams](buffered-io.md) | Buffered transfers, standard input, output and error, terminal detection and dimensions. |
| [`io::buffer_ref`, `io::buffer_const_ref`, and `io::transfer_result`](buffer-ref.md) | Mutable and constant byte ranges and the outcome of one transfer. |
| [Byte streams and UTF-8](byte-streams.md) | Bounded stream transfers, sequential field access, reusable output storage and Unicode scalars. |
| [`io::io_descriptor_ref`](io-descriptor-ref.md) | Non-owning native descriptor or handle. |
| [`io::file_ref`](file-ref.md) | Non-owning file reference with read, write, and close operations. |
| [`io::file`](file.md) | Move-only owner that closes its file. |
| [`io::posix_path`, `io::windows_path`, `io::native_path`](filesystem.md#path-types) | Lexical path operations with explicit or target-selected syntax. |
| [Mapped files, locks and disjoint buffers](mappings.md) | File and anonymous mappings, whole-file locks, byte-range locks and scatter/gather transfers. |
| [Path-based file opening](filesystem.md) | Opening modes, exclusive creation, append mode and temporary paths. |
| [Filesystem operations](filesystem-operations.md) | Metadata, directories, links, whole-file transfers and asynchronous submission. |
| [`io::directory_iterator`, `io::recursive_directory_iterator`](directory-iterators.md) | Single-pass traversal, subtree selection and asynchronous increments. |

**Runtime for coroutines and futures**

| Page | Contents |
| --- | --- |
| [`io::async_runtime`](async-runtime.md) | Asynchronous file and socket operations, coroutine scheduling, futures, and shutdown. |
| [Runtime pools and timers](runtime-services.md) | Worker partitioning and monotonic deadlines. |
| [`io::async_controller`](async-controller.md) | Controller of coroutines that run on a runtime. |

**Standalone processors**

| Page | Contents |
| --- | --- |
| [`io::io_uring_processor`](io-uring-processor.md) | Standalone owner of an io_uring with batched submission and explicit completion processing. |
| [`io::epoll_processor`](epoll-processor.md) | Standalone owner of an epoll instance with shared per-descriptor readiness notifications and explicit event processing. |
| [`io::concurrent_epoll_processor`](epoll-processor.md#concurrent-event-processing) | Shared Linux readiness processor with concurrent registration and event delivery. |
| [`io::kqueue_processor`](kqueue-processor.md) | FreeBSD, OpenBSD and macOS support one-shot and persistent readiness and user events. macOS also supports native AIO. |
| [`io::overlapped_processor`](overlapped-processor.md) | Windows I/O completion port with caller-owned requests and batched completion dispatch. |

## Module options

```quxlang
::linux_use_io_uring OPTION BOOL DEFAULT_VALUE(TRUE);
```

With `io::linux_use_io_uring` enabled, the Linux runtime attempts to create io_uring queues at construction and uses epoll if the rings are unavailable. Disabling the option selects epoll directly. The option affects asynchronous file and socket operations through the runtime on Linux.

An option is a compile-time value that the target configuration of the build
supplies. The value is set in the `options` mapping of the logical module that
maps the `io` sources:

```yaml
modules:
  io:
    source: io
    options:
      linux_use_io_uring: false
```

[Build Options](../../reference/build-options.md) specifies option declarations
and their configuration. The option is configured on the `io` module.

## Target availability

Each declaration exists only on the targets for which its
[`INCLUDE_IF`](../../reference/availability-and-targets.md) condition holds.

| Declaration | Linux | macOS | FreeBSD and OpenBSD | Windows | JVM |
| --- | --- | --- | --- | --- | --- |
| `buffer`, `buffer_ref`, `buffer_const_ref`, `transfer_result`, `operation_cancelled` | Yes | Yes | Yes | Yes | Yes |
| `posix_path`, `windows_path`, `native_path` | Yes | Yes | Yes | Yes | Yes |
| `io_descriptor_ref` | Yes | Yes | Yes | Yes | No |
| `file_ref` | Yes | Yes | Yes | Yes | Yes, with a different member set |
| `file` | Yes | Yes | Yes | Yes | Yes, synchronous cursor transfers |
| `open_read`, `open_read_write`, `open_replace` | Yes | Yes | Yes | Yes | Yes |
| `create_temporary_path` | Yes | Yes | Yes | Yes | Yes, with JVM-specific lifetime rules |
| `open_create_new`, `open_append`, directory operations, metadata, hard links and whole-file transfers | Yes | Yes | Yes | Yes | No |
| `create_symbolic_link`, `read_symbolic_link`, `set_permissions` | Yes | Yes | Yes | No | No |
| `windows_transfer_size` | No | No | No | Yes | No |
| `async_runtime`, `async_controller`, `operation_completion`, `file_stream_read`, `file_stream_write` | Yes | Yes | Yes | Yes | No |
| `epoll_processor`, `concurrent_epoll_processor`, `epoll_operation_ref`, `epoll_events`, `epoll_registration_id`, `epoll_error` | Yes | No | No | No | No |
| `io_uring_processor`, `io_uring_operation_ref`, `io_uring_submission_entry` | Yes | No | No | No | No |
| `kqueue_processor`, `kqueue_target`, `kqueue_error` | No | Yes | Yes | No | No |
| `kqueue_transfer_request`, `kqueue_native_aio_available` | No | Yes | No | No | No |
| `overlapped_processor`, `overlapped_handle_ref`, `overlapped_request`, `overlapped_operation_ref`, `overlapped_completion_result`, `overlapped_error` | No | No | No | Yes | No |

The declarations `file_type`, `file_information`, `filesystem_failure`,
`directory_entry`, `directory_entries`, `async_error`, `io_uring_error`,
`io_uring_completion_result`, `io_uring_submission_id`, `operation_status`, and
the option `linux_use_io_uring` carry no condition and are declared on every
target.

## Conventions

- A type whose name ends in `_ref` is a non-owning value. Copies refer to the
  same native resource, and destruction performs no native operation.
- A `file` is move-only and closes its resource in its destructor.
- Synchronous file transfers and `async_runtime` report native cancellation through `io::operation_cancelled` and other native transfer failures through `io::transfer_failure`. [File transfers](file-ref.md#read_bytes-and-write_bytes)
- Requirements that the source states with `ASSERT` are evaluated only when the
  `ASSERT_ENABLED` policy is enabled.
  [Compilation Policies](../../reference/compilation-policies.md) specifies the
  policy.

## See also

- [Module `net`](../net/index.md)
- [`std::future`](../std/future.md)
- [`std::thread_pool_cort_runtime`](../std/thread-pool-coroutine.md)
- [`std::fmt`](../std/format.md)
- [Thread-pool coroutines](../../reference/thread-pool-coroutines.md)
- [Build Options](../../reference/build-options.md)
