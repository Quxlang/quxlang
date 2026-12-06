# `io::async_runtime`

Module `io` · source file `async_runtime.qxs`

`io::async_runtime` combines a native completion queue, the threads that
process its completions, a pool of file workers, and a coroutine scheduler in
one object. A coroutine launched with `ON(runtime) RUN` runs under an
[`io::async_controller`](async-controller.md), and the file and socket
operations that such a coroutine calls suspend the coroutine until the runtime
completes them. The runtime also returns a
[`std::future`](../std/future.md) for each operation that ordinary code submits
directly. [`io::async_context`](async-context.md) is the lower-level completion
queue with explicit callbacks, and
[`std::thread_pool_cort_runtime`](../std/thread-pool-coroutine.md) is the
coroutine scheduler without I/O.

## Declaration

```quxlang
::async_runtime INCLUDE_IF(OS_LINUX || OS_MACOS || OS_WINDOWS) STRUCT ROOTED
```

`ROOTED` removes copy and move construction, so a runtime remains at its
address for its whole lifetime. Controllers and scheduled invocations hold a
pointer to the runtime. The structure is declared on Linux, macOS, and Windows.

A runtime owns three groups of threads:

| Thread group | Constructor parameter | Work that the group executes |
| --- | --- | --- |
| Scheduler workers | `workers` | Coroutine frames launched on the runtime, and coroutines and functions started with `GO` inside those coroutines. |
| Completion workers | `completion_workers` | Events of the native completion queue: the completion of positioned transfers and the `complete` member of [native operations](native-operation.md). |
| File workers | `file_workers` | Cursor-based transfers, each of which is one synchronous native read or write. |

A coroutine that waits for an operation occupies no thread. The completion of
the operation schedules the next activation of the coroutine on a scheduler
worker.

## Member summary

**Construction and destruction**

| Member | Description |
| --- | --- |
| [`CONSTRUCTOR`](#constructor) | Creates the completion queue and starts every thread group. |
| [`DESTRUCTOR`](#destructor) | Drains the runtime and joins every thread. |
| [`drain`](#drain) | Waits until all scheduled and submitted work has finished. |

**Coroutine launch**

| Member | Description |
| --- | --- |
| [`CO_RUN`](#co_run) | Hook of `ON(runtime) RUN`: selects a coroutine and schedules it. |
| [`launch`](#launch) | Schedules a selected coroutine specialization. |

**Direct submission**

| Member | Description |
| --- | --- |
| [`submit_read_bytes_partial`](#submit_read_bytes) | Submits one native read transfer and returns its future. |
| [`submit_read_bytes`](#submit_read_bytes) | Submits a cursor-based or positioned read and returns its future. |
| [`submit_write_bytes`](#submit_write_bytes) | Submits a complete write of the source range and returns its future. |
| [`submit_write_bytes_partial`](#submit_write_bytes_partial) | Submits one write and returns its future. |
| [`submit`](#submit) | Submits a native operation and returns its future. |

## Member functions

### `CONSTRUCTOR`

```quxlang
.CONSTRUCTOR FUNCTION(@workers SZ DEFAULT(RUNTIME_MODULE::native_thread_count()), @completion_workers SZ DEFAULT(1), @file_workers SZ DEFAULT(2), @entries SZ DEFAULT(256))
```

Creates the native completion queue with capacity `entries`, starts
`file_workers` file workers and `workers` scheduler workers, and attaches an
[`io::thread_pool`](thread-pool.md) with `completion_workers` threads to the
completion queue.

**Parameters**:

- `workers` is the number of scheduler workers and defaults to the number of online logical processors.
- `completion_workers` is the number of threads that process native
  completions.
- `file_workers` is the number of threads that execute cursor-based transfers.
- `entries` is the capacity of the completion queue, with the meaning that the
  constructor of [`io::async_context`](async-context.md#constructor) specifies.

**Checked failures**: `ASSERT` requires `workers`, `completion_workers`,
`file_workers`, and `entries` to be positive, and requires `entries` to be at most 4,294,967,295. The
checks are evaluated only when the `ASSERT_ENABLED` policy is enabled.

**Exceptions**: a native completion queue that cannot be created throws
[`async_error::initialization_failed`](async-context.md#ioasync_error). An
exception that the creation of a thread throws propagates.

### `DESTRUCTOR`

```quxlang
.DESTRUCTOR FUNCTION()
```

Calls [`drain`](#drain) and then joins the completion workers. Coroutine frames
therefore finish their cleanup before the completion workers stop. The
scheduler, the file workers, and the completion queue are destroyed afterwards
as members of the runtime.

**Preconditions**: no other thread submits work to the runtime during
destruction. The destructor does not run on a thread that the runtime owns.

**Exceptions**: the exceptions of
[`thread_pool::join`](thread-pool.md#join) and of the destructor of
[`io::async_context`](async-context.md#destructor) propagate.

### `drain`

```quxlang
.drain FUNCTION() MUT
```

Blocks the calling thread until the following three conditions have been
observed in order: every invocation on the scheduler has finished, including
its cleanup; every operation queued on the file workers has finished; and no
operation of the native completion queue is outstanding.

**Preconditions**: submissions from threads outside the runtime stop before the
call begins. The function is not called from a thread that the runtime owns. A
coroutine that waits for a result that never arrives, such as a read on a
connection whose peer sends no data, keeps the function blocked.

### `CO_RUN`

```quxlang
.CO_RUN FUNCTION(@COROUTINE:child AUTO, @ARGUMENTS:arguments ..., @group MUT->std::task_group DEFAULT(NULL)) MUT: AUTO
```

`CO_RUN` is the hook that the expression `ON(runtime) RUN operation(arguments...)`
invokes. The function selects the coroutine overload of `operation` for the
controller type `io::async_controller` and the types of `arguments`, and
schedules the selected coroutine through [`launch`](#launch), forwarding the
group pointer. For a member coroutine, the receiver is part of the selection.

**Return value**: a [`std::future#T`](../std/future.md), where `T` is the
declared return type of the selected coroutine. The future becomes ready after
the coroutine frame has completed and has been cleaned up. An exception that
leaves the coroutine is delivered through the future.

Arguments are evaluated and captured in the invocation before `CO_RUN` returns.
An argument that is passed to a reference parameter is borrowed; the referenced
object remains alive until the coroutine finishes. An invocation declines
cancellation: the frame of a coroutine that waits for an I/O completion is
retained until the completion arrives.

Within the coroutine, every nested coroutine call, every `GO` expression, and
every coroutine constructor or destructor uses the same runtime, as
[`io::async_controller`](async-controller.md) specifies.
[Thread-pool coroutines](../../reference/thread-pool-coroutines.md) specifies
the `ON ... RUN` and `GO` expressions.

### `launch`

```quxlang
.launch FUNCTION(@COROUTINE:descriptor AUTO, @ARGUMENTS:arguments ..., @group MUT->std::task_group DEFAULT(NULL)) MUT: AUTO
```

Allocates one invocation that holds an `io::async_controller` and the frame of
the coroutine specialization `descriptor`, initializes the frame with
`arguments`, and schedules the invocation on the scheduler workers. `CO_RUN`
and the hooks of `io::async_controller` call the function; `descriptor` is a
coroutine specialization that those callers have already selected.

**Return value**: a `std::future` for the declared return type of `descriptor`.

**Exceptions**: an exception thrown while the invocation is allocated or
scheduled propagates, and the invocation is deallocated.

### `submit_read_bytes`

The submission returns `std::future#VOID` when `@buffer_ref` supplies caller-owned storage, with or without `@read_count`. An allocating submission accepts `@max_bytes` or `@exact_bytes` without an input buffer and returns `std::future#io::buffer`. Every form accepts `@descriptor io_descriptor_ref`, an optional `@offset U64`, and an optional `@read_count WRITE& SZ`. Reads continue until the selected range is filled. An early EOF throws `io::unexpected_eof` unless the output count is supplied. With that output, a short EOF result is successful and the count receives the bytes read. The output storage remains valid through completion and is accessed after the future becomes ready.

`submit_read_bytes_partial` exposes the same parameter forms for one native transfer. Its borrowed form returns `std::future#SZ`; its allocating form returns `std::future#io::buffer`. A short successful prefix is permitted. A zero-byte transfer on a nonempty destination follows the same EOF rule.

### `submit_write_bytes`

The submission accepts `@buffer_ref io::buffer_const_ref` or an owned `@buffer io::buffer` and returns `std::future#SZ`. A mutable view converts to a constant view. Success means that the complete source range has been written. The future yields the source size. An optional offset selects positioned I/O; an additional byte count is not accepted.

### `submit_write_bytes_partial`

The submission accepts the same arguments as `submit_write_bytes` and returns `std::future#SZ`. It performs one transfer. The future yields the transferred prefix size, which can be smaller than the source range.

All submission functions preserve the [standard file byte-transfer contract](file-ref.md#read_bytes-and-write_bytes). Native failures and cancellation are delivered as exceptions on result retrieval. Low-level callback APIs retain their native status records.

### `submit`

```quxlang
.submit FUNCTION(@operation AUTO& AUTO(operation_type)) MUT: std::future#(operation_type::value_type)
```

Passes `operation` to [`async_context::submit`](async-context.md#submit) of the
completion queue of the runtime. The runtime takes ownership of the operation,
starts it on the calling thread, and processes its notifications on the
completion workers. [Native operations](native-operation.md) specifies the
members that `operation_type` supplies.

**Return value**: a future for the value of the operation. An exception that
the operation throws is delivered through the future.

**Preconditions**: every resource that the operation refers to outlives the
completion of the operation.

## Coroutine operations

The following operations suspend when a coroutine controlled by
`io::async_controller` calls them. File operations use controller interception;
socket operations select their coroutine overloads. Calls from ordinary
functions execute synchronously.

| Type | Operations |
| --- | --- |
| [`io::file_ref`](file-ref.md#asynchronous-execution), [`io::file`](file.md#asynchronous-execution) | `read_bytes`, `read_bytes_partial`, `write_bytes`, `write_bytes_partial` (intercepted cursor and positioned calls) |
| [`net::tcp_connection`, `net::tcp_connection_ref`](../net/tcp-connection.md) | `connect`, `read`, `write` |
| [`net::tcp_listener`, `net::tcp_listener_ref`](../net/tcp-listener.md) | `accept` |
| [`net::udp_session`, `net::udp_session_ref`](../net/udp-session.md) | `send`, `receive` |

## Target restrictions

The structure is declared when `OS_LINUX || OS_MACOS || OS_WINDOWS` holds. The
completion queue is the [`io::async_context`](async-context.md) backend of the
target: io_uring or epoll on Linux, according to the option
[`io::linux_use_io_uring`](index.md#module-options); kqueue on macOS; and an I/O
completion port on Windows. On Linux with the epoll backend, the completion
queue owns an additional internal worker pool that executes positioned file
transfers, as [Platform implementations](async-context.md#platform-implementations)
describes.

## Example

The program reads from `/dev/zero` through both direct submission forms and
through a coroutine.

```quxlang
--8<-- "example-programs/reference-programs/runtime_transfers/main.qxs"
```

Output on macOS ARM64:

```text
--8<-- "example-programs/reference-programs/runtime_transfers/expected-output.txt"
```

## See also

- [`io::async_controller`](async-controller.md)
- [`io::async_context`](async-context.md)
- [`io::thread_pool`](thread-pool.md)
- [Native operations](native-operation.md)
- [`std::future`](../std/future.md)
- [`std::thread_pool_cort_runtime`](../std/thread-pool-coroutine.md)
- [Thread-pool coroutines](../../reference/thread-pool-coroutines.md)
- [Module `net`](../net/index.md)
