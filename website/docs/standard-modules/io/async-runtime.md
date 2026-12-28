# `io::async_runtime`

Module `io` · source files `async_runtime.qxs`, `operation_group.qxs` and `readiness_wait.qxs`

`async_runtime` schedules coroutines and performs asynchronous file and socket I/O on Linux, FreeBSD, OpenBSD, macOS and Windows. A caller can start an operation from any thread. Its descriptor and caller-provided storage must outlive completion.

## Declaration

```quxlang
::async_runtime INCLUDE_IF(OS_IS_LINUX || OS_IS_MACOS || OS_IS_BSD || OS_IS_WINDOWS) STRUCT ROOTED
```

A runtime occupies a stable address for the lifetime of its workers and outstanding operations.

```quxlang
.CONSTRUCTOR FUNCTION(@entries U32 DEFAULT(256), @file_workers SZ DEFAULT(2),
  @workers SZ DEFAULT(RUNTIME_MODULE::native_thread_count()), @cooperative BOOL DEFAULT(FALSE))
.batching_uring_submissions INCLUDE_IF(OS_IS_LINUX) FUNCTION() CONST: BOOL
.try_immediate_operation INCLUDE_IF(OS_IS_LINUX) FUNCTION() CONST: BOOL
```

## Filesystem operations

The [filesystem submission table](filesystem-operations.md#asynchronous-execution)
specifies the `submit_` members for opening, metadata, truncation, synchronization, closing,
enumeration, directory changes, links and whole-file operations. For example,
`runtime.submit_open_read(@path name)` returns `std::future#io::file`. A
successful `get()` transfers the open file to the consumer. The submission owns
the pathname. A descriptor or a buffer view still requires the underlying
resource to remain valid until completion.

The same functions run directly in coroutines on the runtime. The controller
adapts `file.information()`, `file.truncate()` and `file.synchronize()` to the open descriptor.
A named path operation such as `io::read_directory(@path name)` selects an
I/O coroutine overload. The runtime includes kernel requests and worker jobs
in its outstanding work count.

[Directory iterators](directory-iterators.md#coroutines-and-futures) support
ordinary iterator loops inside a coroutine. The members `submit_directory_iterator`
and `submit_recursive_directory_iterator` return futures for initial positions.
The member `submit_advance(@iterator cursor)` retains the shared position
and returns a future indicating whether another entry exists.

## Byte transfers

The runtime exposes explicitly named submission functions. Range views pass by value; their backing storage and the descriptor remain valid through completion.

| Submission | Result |
| --- | --- |
| `submit_read_bytes(@descriptor, @buffer_ref, ...)` | `std::future#VOID` |
| `submit_read_bytes(@descriptor, @max_bytes, ...)` | `std::future#io::buffer` |
| `submit_read_bytes(@descriptor, @exact_bytes, ...)` | `std::future#io::buffer` |
| `submit_read_bytes_partial(@descriptor, @buffer_ref, ...)` | `std::future#SZ` |
| `submit_read_bytes_partial(@descriptor, @max_bytes, ...)` | `std::future#io::buffer` |
| `submit_write_bytes(@descriptor, @buffer_ref, ...)` | `std::future#SZ` |
| `submit_write_bytes(@descriptor, @buffer, ...)` | `std::future#SZ` |
| `submit_write_bytes_partial(@descriptor, @buffer_ref, ...)` | `std::future#SZ` |
| `submit_write_bytes_partial(@descriptor, @buffer, ...)` | `std::future#SZ` |

`submit_write_bytes` completes the entire source range or throws on result retrieval. `submit_write_bytes_partial` performs one transfer and returns the completed prefix size. Both accept `buffer_const_ref` for caller-provided sources, including converted mutable views, or an owned buffer. Neither accepts an additional byte count. Subranges select shorter sources.

On POSIX, a read from an empty nonblocking pipe stays pending until data arrives or the last writer closes. A write to a full nonblocking pipe stays pending until space becomes available or the pipe reports a terminal error. A partial transfer can complete with the first successful prefix. A complete transfer continues with the remaining range. These rules also apply to file calls intercepted inside a coroutine.

An allocating read accepts no input buffer and requires a maximum or exact byte count. `submit_read_bytes` continues until the selected range is filled. An early EOF throws `io::unexpected_eof` unless `@read_count WRITE& SZ` is supplied. With that output, EOF permits a short result and the count receives the total number of bytes read. The output storage remains valid through completion and is read only after the future becomes ready. `submit_read_bytes_partial` performs one native transfer and applies the same zero-byte EOF rule. An optional `@position U64` selects an absolute byte position for a read or write. Each short transfer continues at that position plus the completed byte count. Omitting the position uses the descriptor's shared cursor. The `@offset` spelling is also accepted. [File transfer contract](file-ref.md#read_bytes-and-write_bytes)

## File call interception

The runtime's `async_controller::CO_FUNCTUM_CALL` intercepts ordinary call expressions before overload resolution. The controller normalizes bound receivers through the coroutine-call protocol, identifies supported file operations by callable identity, and constructs the runtime-owned adaptation. `file` and `file_ref` retain ordinary synchronous declarations and contain no runtime-specific awaitable factories.

```quxlang
::read_header FUNCTION(@file io::file_ref, @destination io::buffer_ref) ASYNC: VOID
{
  file.read_bytes(@buffer_ref destination, @position 0, @exact_bytes 16);
}
```

The call expression preserves the synchronous result type: `VOID` for a read into a caller-provided buffer and `io::buffer` for an allocating read. The runtime's awaitable is internal to interception. Ordinary functions that return futures retain those futures as their values; interception does not implicitly unwrap them.

Bound and explicitly specialized file methods use the same adaptation. Within a coroutine, `GO file.read_bytes(@position 0, @exact_bytes 16)` captures the call and returns a `std::future#io::buffer`. Task groups retain completion tracking. The file and caller-provided storage remain valid through completion. An external caller uses an explicit submission function or launches a coroutine through `ON(runtime) RUN`; `RUN` itself requires a coroutine declaration.

The adapter covers the complete byte-transfer operation, including allocation and continuation across short native transfers. Calling an ordinary synchronous function does not recursively intercept its body. A composite asynchronous algorithm can instead execute as a coroutine, whose file calls use the current controller.

The EOF rule also applies to allocating reads and to `@exact_bytes` requests. Empty requests complete immediately and initialize an optional output count to zero. Native failures and cancellation are delivered through call resumption or future retrieval. Cancellation throws `io::operation_cancelled`; other native failures throw `io::transfer_failure`. An exception does not roll back a previously completed prefix.

## Socket operations

TCP listeners, TCP connections and UDP sessions expose asynchronous member operations through their owners and references. The `async_accept`, `async_connect`, `async_send` and `async_receive` members return futures. TCP connections use `submit_read_bytes`, `submit_read_bytes_partial`, `submit_write_bytes` and `submit_write_bytes_partial` for [byte transfers](../net/socket-operations.md#tcp-byte-transfers). The corresponding coroutine members use the runtime selected by `ON(runtime) RUN`. An accepted connection transfers ownership to the caller. A pending socket operation retains its native request until completion. [Socket operations](../net/socket-operations.md)

## Coordinated failure

A rooted `io::operation_group` records the first failure shared by a set
of long-lived operations. `fail(reason)` accepts a nonempty `EXCEPTION_PTR`,
publishes it and requests interruption of registered operations. Further
calls preserve that exception. `stopping()` reports whether a failure was
published. `check()` rethrows it.

An `io::stop_registration` attaches once with `attach(@group group,
@target target)`. The target's `interrupt()` requests completion without
waiting, throwing or reentering the group. A registration after failure
requests interruption immediately. The target and group must outlive the
registration. Destroying the registration synchronizes with delivery.
The owner joins the tasks before destroying the group. Group failure
leaves unrelated operations on the same runtime available.

On Linux, macOS and BSD, `io::readiness_wait` waits for an opportunity
to retry a nonblocking operation. Its constructor takes `@runtime`,
`@group`, `@descriptor` and a Boolean `@writing`. The descriptor and
group must outlive the wait. A readiness notification permits a retry
that can again report that the operation would block. Group failure
interrupts this wait and propagates the recorded exception. On Windows,
grouped socket operations request cancellation of the individual
overlapped request and wait for terminal completion before releasing
its storage.

## Process operations

The [`process` module](../process/index.md) adapts command launches, pipe transfers and exit waits to the runtime. A pending pipe transfer or exit wait leaves the file worker pool available to other operations.

`io::worker_operation#Request` constructs a request from the arguments following `@runtime`. A request defines `value_type` and an `execute()` member that returns that type. The operation runs the member in the bounded file worker pool and delivers its result or exception through `AWAIT` or `io::submit_operation`. A non-void result type requires default construction and move assignment. The operation owns the request. Storage referenced by the request must remain valid through completion. The runtime reserves the request member names `prepare` and `try_complete` for native optimizations.

On Windows, `watch_handle(@packet ADDRESS, @target ADDRESS, @request MUT& io::overlapped_request)` submits one wait to the runtime's [completion port](overlapped-processor.md#processor-members).

## Scheduling and shutdown

`ON(runtime) RUN` launches a coroutine and returns a future for its result. The runtime assigns an [I/O controller](async-controller.md) that preserves the selected runtime across nested calls and `GO` expressions.

The runtime defaults to one scheduler worker per online logical processor. The `worker_count()` member returns the configured scheduler size. The scheduler requires a positive `@workers` count. The io_uring backend uses rings for byte transfers, file opens, status queries, truncation, synchronization and supported directory-entry changes. It accepts `@file_workers 0` and permits one fallback worker in that case. On epoll, kqueue and Windows, `@file_workers` must be positive. It sets the capacity of the pool shared by cursor transfers and blocking filesystem operations. The same argument determines the capacity of the separate positioned transfer pool on FreeBSD and OpenBSD and the positioned transfer fallback on macOS. Its default is two.

A blocking file pool starts threads on demand. Queued and running operations both count toward demand. A blocking pipe read can occupy one file worker. When a nonblocking descriptor reports that a cursor transfer would block, epoll or kqueue waits for readiness and releases the file worker for other operations. Operations beyond the pool capacity wait in submission order. A failed processor-count query selects one worker for pools sized from processor topology.

The Linux runtime selects epoll if ring setup fails or the kernel lacks `IORING_FEAT_RW_CUR_POS`. On the io_uring backend, a byte operation issues `IORING_OP_READ` or `IORING_OP_WRITE` and receives the byte count or native error from the completion queue. A cursor request uses the kernel's current-position offset. A positioned request puts its absolute byte position in the submission entry. A completion that requires another transfer submits the remaining range on the same ring. Concurrent transfers to independent ranges of one file can each specify their own position. Cursor transfers on the same file description require serialization when their ordering matters.

On Linux with io_uring, `@entries` requests the capacity of the submission queue and the completion queue on each worker’s ring. The default is 256 entries per queue. The kernel can reuse a submission slot as soon as it consumes the entry, while the I/O itself can remain pending. The number of outstanding operations can therefore exceed the number of slots.

The numeric module option `io::async_io_batch_idle_threshold` specifies how
many milliseconds a worker must stay busy before it can batch local io_uring
submissions. The default is 10. Each worker starts a new interval at startup
and when it leaves an idle wait. The worker submits each operation immediately
until the interval reaches the threshold. It can then batch submissions until
the next idle wait. Time spent waiting contributes nothing to the interval.
A value of zero permits batching immediately.

```yaml
io:
  source: io
  options:
    async_io_batch_idle_threshold: 10
```

External submissions flush earlier entries and submit immediately.
`batching_uring_submissions()` reports the current worker's batching
decision for this runtime. During batching, a worker can attempt a nonblocking
TCP send in the activation that produced the bytes. Accepts and these sends
share an allowance of one immediate attempt per submission slot per activation.
Once the worker exhausts the allowance, further operations join the ring.

The worker submits a batch when it reaches 64 requests or the configured ring
capacity, whichever is smaller. The worker flushes partial batches every 64
activations and before waiting. On each periodic pass, an available reaper
tries to submit pending entries on every ring before it dispatches completion
callbacks. It schedules the next pass after 1 ms if it observes a peer running
an activation and after 5 ms otherwise. If another producer holds a ring's
submission lock, the reaper skips that ring and retries on the next pass.
Scheduling delays and lock contention can extend the interval.

If the kernel rejects a suffix of an accepted batch, each unconsumed operation
receives the native error as its terminal completion. The consumed prefix
receives its kernel completions.

`try_immediate_operation()` reserves one nonblocking attempt from the active
worker's allowance. The allowance equals the submission queue capacity at the
start of each scheduler activation. The method returns `FALSE` when the
allowance runs out or the caller runs outside the runtime's own ring.
TCP listeners use this allowance to accept queued connections while
giving other ready operations time to run.

The default scheduling mode permits Linux to interrupt the submitting thread
to process pending completions. The optional `@cooperative TRUE` requests
[`IORING_SETUP_COOP_TASKRUN`](https://man7.org/linux/man-pages/man2/io_uring_setup.2.html)
on supported kernels. **Every submitting thread must enter the kernel regularly**
in this mode. The scheduler checks for deferred task work at dispatch intervals.
A thread executing unbounded user code can delay a completion indefinitely.
The reaper can submit pending requests and consume posted completions. Only the
submitting thread can run its pending kernel task work. Other backends ignore
this option.

Each nested coroutine has a heap-owned invocation. A worker can take a child directly from its current invocation after returning to the dispatch loop. Independent launches can be stolen by another worker.

On Linux with io_uring, each parked worker waits for completions on its own ring and for CPU work on the shared FIFO. A producer that publishes CPU work can interrupt any available worker, including a worker waiting for I/O. On kernels that accept `IORING_OP_FUTEX_WAIT`, the worker submits a wait on its own 32-bit generation. The producer advances that generation and calls `FUTEX_WAKE`. A kernel without the operation uses a per-worker eventfd alongside the ring descriptor. Both paths retain a wake that arrives before the worker enters its wait.

On Linux, `io_uring_worker_counts()` returns an optional snapshot of the live scheduler workers. The four counts are mutually exclusive. `idle` counts parked workers without application I/O, `io_wait` counts parked workers with outstanding application I/O, `reaper` counts the elected worker that also services other rings, and `cpu_busy` counts workers in the dispatch loop or a user activation. A pool with multiple workers can elect one reaper. A single-worker pool waits directly on its ring. The optional is empty when the runtime selects epoll.

On the shared-processor backends, an idle scheduler worker polls for kernel events and transfers polling responsibility before running a user activation. When every worker is busy, pending kernel completions can wait until a worker becomes available.

A worker coroutine uses `AWAIT(future)` to suspend until a future is ready. The worker can then service I/O and run other coroutines. Calling `future.get()` on a pending result blocks the native thread. If every worker blocks waiting for I/O that the same runtime must deliver, the runtime can deadlock.

After external producers finish submitting, one external thread can call `drain()` to wait for accepted I/O, scheduled coroutines and work they submit. A coroutine may return a pending file-transfer future. In that case, `drain()` waits for the transfer and its result publication even after the submitting coroutine has returned. Destruction drains accepted work and joins the runtime threads.

On Linux a custom native operation using `submit_uring(@operation)` participates in drain through `io::operation_completion`. Its owner calls `begin()` before submission, `abandon()` on rejection, and `finish()` after recording the terminal result. The scheduler counts the operation through notification of its continuation.

| Backend | Operation delivery |
| --- | --- |
| Linux with io_uring | A worker reserved for newly published CPU work takes an activation from the shared FIFO first. At other dispatch boundaries it drains up to 64 completions on its ring. An elected reaper also waits for readiness on rings whose owners have yet to enter their dispatch loops. The reaper can collect completions from a peer that stayed in the same activation across consecutive samples. It publishes those continuations to the shared FIFO. A ring has one completion consumer at a time. |
| Linux with epoll | Nonblocking sockets use one-shot readiness. Positioned transfers use a dedicated file worker pool with a fixed capacity of one worker per online physical core. Cursor transfers use the pool sized by `@file_workers`. |
| FreeBSD and OpenBSD | Socket operations retry after kqueue readiness. File workers perform cursor and positioned transfers. |
| macOS | Socket operations retry after kqueue readiness. On macOS 26 (Darwin 25) and later, positioned reads and writes use `aio_read` and `aio_write` with `SIGEV_KEVENT`. A scheduler worker receives the transfer result through kqueue. File workers perform cursor transfers and handle positioned transfers on older kernels or when AIO submission returns `EAGAIN`. |
| Windows | Positioned file and socket operations use overlapped requests. Accepted operations complete through the port, including immediate native successes. |

Windows submissions require an overlapped handle using ordinary completion notification. A handle must be unassociated or already associated with this runtime's port and required completion key. This applies to all aliases and to concurrent submissions. A repeated association can yield `ERROR_INVALID_PARAMETER` even on the correct port. The caller is responsible for port identity. Handles imported with `FILE_SKIP_COMPLETION_PORT_ON_SUCCESS` enabled violate the notification requirement. [Descriptor lifetime and association](io-descriptor-ref.md)

On Linux with io_uring, a follow-up submission from a completion callback uses the ring that delivered the completion. Submissions from the same external thread to a given runtime also share a ring. Descriptor-based cancellation can reach these submissions on their original ring.

## `io::async_error`

```quxlang
::async_error ENUM [initialization_failed, submission_failed];
```

| Enumerator | Condition |
| --- | --- |
| `initialization_failed` | The scheduler worker count is zero or the selected backend requires a file worker pool and its configured capacity is zero. |
| `submission_failed` | A Linux socket operation could not register or submit its native request. |

## Example

The program reads from a file through cursor and positioned submissions, then launches a coroutine whose file calls use the same runtime.

```quxlang
--8<-- "example-programs/reference-programs/runtime_transfers/main.qxs"
```

```text
--8<-- "example-programs/reference-programs/runtime_transfers/expected-output.txt"
```
