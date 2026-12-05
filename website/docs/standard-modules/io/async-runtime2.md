# `io::async_runtime2`

`async_runtime2` schedules coroutines and performs asynchronous file and socket I/O on Linux, macOS and Windows. A caller can start an operation from any thread. Its descriptor and borrowed storage must outlive completion.

## Positioned file transfers

`read(@descriptor, @buffer, @offset)` and `write(@descriptor, @buffer, @offset)` return a `std::future#io::transfer_result`. The offset is an unsigned byte position through `2⁶³ − 1`. Positioned transfers preserve the shared file cursor. Omitting the offset selects a cursor transfer on a blocking file worker. Windows cursor transfers require a synchronous handle.

## File member coroutines

The `@result` overload retains the destination reference until a successful transfer resumes the caller and initializes the result. For positioned transfers on macOS and Windows, the calling frame holds the concrete operation. On Linux it awaits the future of the selected backend's operation.

A direct launch such as `ON(runtime) RUN file.read(@buffer bytes, @offset 0, @result received)` uses the same transfer operation. The file, buffer storage and output destination must outlive the launch. Successful completion of the launch future makes the transferred byte count available in `received.size`.

```quxlang
::read_header COROUTINE(@file io::file_ref, @buffer io::buffer_ref): SZ
{
  VAR received io::transfer_result;
  file.read(@buffer buffer, @offset 0, @result received);
  RETURN received.size;
}
```

A successful read can return fewer bytes than requested. A nonempty read at end of file returns zero bytes. Failed transfers throw on result retrieval, including retrieval through `AWAIT`, the file member, or `future.get()`. Cancellation reported by the operating system throws `io::operation_cancelled`. The awaiting coroutine can catch the exception, perform cleanup and rethrow it. A cancellation request racing with a successful completion can yield a normal result.

## Byte transfers

Files and TCP connections provide `read_bytes` and `write_bytes`. An owning `@buffer` argument passes an `io::buffer` by value. An owned read returns a buffer sized to the bytes received. A borrowed `@buffer_ref` argument passes an `io::buffer_ref` by value. A borrowed read writes into the referenced bytes and returns the count. The backing storage must stay valid through completion. Writes return the count for either argument form.

`read_bytes(@max_bytes 4096)` returns up to 4096 bytes and returns an empty buffer at end-of-data. `read_bytes(@exact_bytes 16)` continues through short reads and throws `io::unexpected_end_of_data` if the stream ends early. Both counts are in bytes. An exact request larger than a supplied borrowed range throws `io::invalid_transfer_size` before issuing I/O.

If an exact read into `@buffer_ref` reaches end-of-data after reading a prefix, that prefix is present in the caller's storage when the exception is delivered. An exact write continues after a short write and throws `io::incomplete_write` if a nonempty transfer makes zero progress.

## Socket operations

TCP listeners, TCP connections and UDP sessions expose asynchronous member operations through their owners and references. The `async_accept`, `async_connect`, `async_read`, `async_write`, `async_send` and `async_receive` members return futures. The corresponding coroutine members use the runtime selected by `ON(runtime) RUN`. An accepted connection transfers ownership to the caller. A pending socket operation retains its native request until completion. [Socket operations](../net/socket-operations.md)

## Scheduling and shutdown

`async_runtime2(@entries, @file_workers, @workers)` defaults to one scheduler worker per online logical processor. The `worker_count()` member returns the configured scheduler size. The `@file_workers` argument defaults to two and sets the capacity of the cursor transfer pool and the macOS positioned transfer fallback pool. Both configurable worker counts must be positive.

A blocking file pool starts threads on demand. Queued and running operations both count toward demand. For example, a pending pipe read can occupy one file worker while another worker handles a write to an unrelated file. Operations beyond the pool capacity wait in submission order. A failed processor-count query selects one worker for pools sized from processor topology.

On Linux with io_uring, `@entries` requests the capacity of the submission queue and the completion queue on each worker’s ring. The default is 256 entries per queue. The kernel can reuse a submission slot as soon as it consumes the entry, while the I/O itself can remain pending. The number of outstanding operations can therefore exceed the number of slots.

Each nested coroutine has a heap-owned invocation. A worker can take a child directly from its current invocation after returning to the dispatch loop. Independent launches can be stolen by another worker.

An idle scheduler worker polls for kernel events. It can collect successive batches and transfers polling responsibility before running a user activation. When every worker is busy, pending kernel completions can wait until a worker becomes available.

A worker coroutine uses `AWAIT(future)` to suspend until a future is ready. The worker can then service I/O and run other coroutines. Calling `future.get()` on a pending result blocks the native thread. If every worker blocks waiting for I/O that the same runtime must deliver, the runtime can deadlock.

After external producers finish submitting, one external thread can call `drain()` to wait for accepted I/O, scheduled coroutines and work they submit. A coroutine may return a pending file-transfer future. In that case, `drain()` waits for the transfer and its result publication even after the submitting coroutine has returned. Destruction drains accepted work and joins the runtime threads.

On Linux a custom native operation using `submit_uring(@operation)` participates in drain through `io::operation_completion`. Its owner calls `begin()` before submission, `abandon()` on rejection, and `finish()` after recording the terminal result. The scheduler counts the operation through notification of its continuation.

| Backend | Operation delivery |
| --- | --- |
| Linux with io_uring | A worker submits to its own ring and drains a bounded batch of completions before taking another activation. An idle worker waits on the ring descriptors through epoll and can drain rings whose owners are parked. A reaper drains ready rings whose owners stay inside one activation across consecutive samples, spaced 2 ms apart. The reaper publishes ready continuations for the scheduler workers to execute. At most one thread drains a ring at a time. The scheduler uses an eventfd to interrupt the idle wait for new scheduler work and shutdown. |
| Linux with epoll | Nonblocking sockets use one-shot readiness. Positioned transfers use a dedicated file worker pool with a fixed capacity of one worker per online physical core. Cursor transfers use the pool sized by `@file_workers`. |
| macOS | Socket operations retry after kqueue readiness. On macOS 26 (Darwin 25) and later, positioned reads and writes use `aio_read` and `aio_write` with `SIGEV_KEVENT`. A scheduler worker receives the transfer result through kqueue. File workers perform cursor transfers and handle positioned transfers on older kernels or when AIO submission returns `EAGAIN`. |
| Windows | Positioned file and socket operations use overlapped requests. Accepted operations complete through the port, including immediate native successes. |

Windows submissions require an overlapped handle using ordinary completion notification. A handle must be unassociated or already associated with this runtime's port and required completion key. This applies to all aliases and to concurrent submissions. A repeated association can yield `ERROR_INVALID_PARAMETER` even on the correct port. The caller is responsible for port identity. Handles imported with `FILE_SKIP_COMPLETION_PORT_ON_SUCCESS` enabled violate the notification requirement. [Descriptor lifetime and association](io-descriptor-ref.md)

On Linux with io_uring, a follow-up submission from a completion callback uses the ring that delivered the completion. Submissions from the same external thread to a given runtime also share a ring. Descriptor-based cancellation can reach these submissions on their original ring.
