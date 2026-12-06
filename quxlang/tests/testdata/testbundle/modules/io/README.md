# Standard I/O module

The `io` module provides borrowed native descriptors, file ownership, and
asynchronous file operations. A target that uses this module declares
`io: {source: io}` in its module map. Source files import it with `IMPORT io;`.

`io::io_descriptor_ref` stores a native POSIX descriptor or Windows handle.
`native_handle()` exposes the stored value to system interfaces, and `is_valid()`
checks the platform's invalid values. Copies borrow the same resource.

`io::file_ref` is a resource reference object. Its `descriptor` field contains an
`io_descriptor_ref`. Its `read_bytes`, `write_bytes`, and `close` operations act directly on
the resource. Destruction performs no resource operation. Closing a reference
invalidates every reference to that native resource; the reference values do not
track this change.

`io::file` is a move-only automatic resource management object. Construction from
`@native_ref` transfers responsibility for closing the file. `reference()` borrows
the resource, and `release()` transfers responsibility back to the caller. Moving
empties the source. Destruction closes an owned file. Explicit `close()` releases
ownership before attempting the native close and reports its success.

A borrowed read accepts `@buffer_ref io::buffer_ref(@data bytes, @size count)`
and returns `VOID`, with an optional `@read_count WRITE& SZ` output. An allocating read accepts `@max_bytes` or
`@exact_bytes` and returns a new `io::buffer`; it accepts no input buffer.
Writes accept a borrowed `buffer_const_ref` or owned storage and return a byte
count. `write_bytes` completes the source range or throws; `write_bytes_partial`
performs one transfer and returns its prefix size. Both use the source range
size without an additional count argument. Mutable views convert to constant
views. Complete reads repeat until the requested range is filled. Early EOF
throws `io::unexpected_eof` unless `@read_count` is supplied, in which case
the output receives the completed prefix size. Borrowed storage remains valid through completion.

`io::buffer_ref` and `io::buffer_const_ref` have range semantics similar to
`std::span#BYTE`. Their representations may use platform-specific layouts
optimized for I/O operations.
`subrange(@offset, @size)` references part of an existing range, and
`subrange(@offset)` references its remaining bytes. Both operations share the
original storage without allocating or copying bytes. Their bounds preconditions
are unchecked, and portable code does not depend on the reference's binary layout.

## Coroutine execution

`io::async_runtime` owns a `std::thread_pool_cort_runtime` for coroutine execution,
a platform completion queue, completion workers, and workers for cursor-based
file operations. `ON(runtime) RUN operation(...)` returns a standard future.
Nested coroutine calls and `GO` operations retain the runtime's I/O controller.
The runtime drains scheduled coroutine frames and their cleanup before stopping
completion workers. Submission from other threads must stop before destruction.

```quxlang
::read_block COROUTINE(@source io::file_ref, @buffer io::buffer_ref): VOID
{
  source.read_bytes(@buffer_ref buffer, @offset 0);
}
```

The I/O controller intercepts `read_bytes`, `write_bytes`, and `write_bytes_partial` through
`CO_FUNCTUM_CALL` and constructs the runtime's awaitable. File types contain
ordinary synchronous declarations and have no runtime dependency. Calls with
`@offset U64` submit positioned native transfers. Calls without
an offset perform cursor-based transfers on file workers; the operating system
manages the shared file position. Ordinary synchronous calls execute native
transfers directly. A file owner, its references, and buffer storage
remain valid through completion. Concurrent operations require independently
synchronized buffers. Windows positioned operations require handles opened with
`FILE_FLAG_OVERLAPPED`; a handle belongs to one completion port.

The runtime constructor accepts positive `@workers`, `@completion_workers`,
`@file_workers`, and `@entries` counts. Their defaults are the number of online logical processors, 1, 2, and 256, respectively.
The completion worker count cannot exceed the entry count. Queue creation failure
throws `io::async_error::initialization_failed`. Submission and native transfer
failures produce exceptions. Explicit `submit_read_bytes`, `submit_write_bytes`, and
`submit_write_bytes_partial` calls return futures whose values have the same logical result types. Low-level
callback APIs retain `io::transfer_result` status records. Requests retain their state
until completion, including when a future consumer releases its ownership.

## Platform selection

macOS uses `io::kqueue_async_runtime`, which receives POSIX AIO completions.
Windows uses `io::overlapped_async_runtime`, which receives I/O completion-port
packets. Linux selects its backend with the Boolean `io::linux_use_io_uring`
`OPTION`, whose default value is `TRUE`.

```yaml
io:
  source: io
  options:
    linux_use_io_uring: false
```

The default Linux backend is `io::io_uring_async_runtime`. Setting the option to
`FALSE` selects `io::epoll_async_runtime`. The epoll backend executes positioned
file transfers on I/O workers and delivers their completion records through an
eventfd registered with epoll. Regular files do not provide epoll readiness
notifications. The selected platform runtime exposes the `async_context` queue
API, including callback submissions and `wait_one()`. `io::thread_pool` owns
completion consumers for that API; `io::async_runtime` manages these consumers
automatically. Completion callbacks complete without throwing.

`read_bytes` continues until the selected destination is filled. Early EOF throws `io::unexpected_eof` unless `@read_count WRITE& SZ` is supplied. The output permits a short EOF result and receives the total byte count. `read_bytes_partial` performs one native transfer with the same zero-byte EOF rule. Runtime submissions and intercepted calls preserve these contracts; output count storage remains valid through completion.
