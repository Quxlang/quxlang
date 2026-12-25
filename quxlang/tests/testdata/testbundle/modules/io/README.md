# Standard I/O module

The `io` module provides non-owning native descriptors, file ownership, and
asynchronous file operations. A target that uses this module declares
`io: {source: io}` in its module map. Source files import it with `IMPORT io;`.

`io::print` and `io::println` write literal text to standard output.
`io::printf` and `io::printfln` use the format string and argument rules of
`std::fmt`. The `eprint`, `eprintln`, `eprintf` and `eprintfln` functions write
to standard error. The `ln` variants append a newline. Every call flushes the
selected stream before returning.

`io::standard_input()`, `io::standard_output()` and `io::standard_error()` return non-owning file
references on native targets. `io::buffered_reader` and `io::buffered_writer`
buffer transfers through file references.

`io::io_descriptor_ref` stores a native POSIX descriptor or Windows handle.
`native_handle()` exposes the stored value to system interfaces, and `is_valid()`
checks the platform's invalid values. Copies reference the same resource.

`io::file_ref` is a resource reference object. Its `descriptor` field contains an
`io_descriptor_ref`. Its `read_bytes`, `write_bytes`, and `close` operations act directly on
the resource. Destruction performs no resource operation. Closing a reference
invalidates every reference to that native resource; the reference values do not
track this change.

`io::file` is a move-only automatic resource management object. Construction from
`@native_ref` transfers responsibility for closing the file. `reference()` returns
a non-owning `io::file_ref`, and `release()` transfers responsibility back to the caller. Moving
empties the source. Destruction closes an owned file. Explicit `close()` releases
ownership before attempting the native close and reports its success.

Native targets support directory enumeration and creation, metadata queries,
renames, hard links, removals and whole-file transfers. `io::information` follows
the last symbolic link and `io::link_information` reports the entry itself.
`file.information()` queries an open object. `file.truncate(@size length)`
changes its length. `file.synchronize()` requests synchronization of that object.
`io::native_path` selects the target’s path syntax.

`io::is_terminal` tests a file reference for terminal support and
`io::terminal_size` reports the visible grid. `io::read_all` and `io::copy_stream`
support bounded stream transfers. Buffered readers accept bounded fields and
lines, lookahead and skipping.

`io::mapped_region` owns private anonymous pages or a file view.
`io::file_lock` and `io::range_lock` release locks at scope exit.
`io::read_scattered` and `io::write_gathered` transfer disjoint byte ranges.

`io::directory_iterator` traverses one directory. `io::recursive_directory_iterator`
visits each directory before its children. Both work as single-pass ranges in
`LOOP ITEM` and as explicit iterators. Copies share a position. The recursive
iterator supports `depth()`, `disable_recursion_pending()` and `pop()`. An I/O
coroutine consumes buffered entries directly and suspends for native reads.
The runtime provides `submit_directory_iterator`, `submit_recursive_directory_iterator`
and `submit_advance` for explicit future-based traversal.

A filesystem call in an I/O coroutine keeps its path arguments alive through
completion. The explicit `submit_` members of `io::async_runtime` return futures.
For example, `submit_open_read` returns a future that delivers an owning file.
Linux uses io_uring for supported single requests. Blocking operations and
multi-step helpers run in a bounded file worker pool.

A read into a caller-provided buffer accepts `@buffer_ref io::buffer_ref(@data bytes, @size count)`
and returns `VOID`, with an optional `@read_count WRITE& SZ` output. An allocating read accepts `@max_bytes` or
`@exact_bytes` and returns a new `io::buffer`; it accepts no input buffer.
Writes accept a `buffer_const_ref` or owned storage and return a byte
count. `write_bytes` completes the source range or throws; `write_bytes_partial`
performs one transfer and returns its prefix size. Both use the source range
size without an additional count argument. Mutable views convert to constant
views. Complete reads repeat until the requested range is filled. Early EOF
throws `io::unexpected_eof` unless `@read_count` is supplied, in which case
the output receives the completed prefix size. Caller-provided storage remains valid through completion.

`io::buffer_ref` and `io::buffer_const_ref` have range semantics similar to
`std::span#BYTE`. Their representations may use platform-specific layouts
optimized for I/O operations.
`subrange(@offset, @size)` references part of an existing range, and
`subrange(@offset)` references its remaining bytes. Both operations share the
original storage without allocating or copying bytes. Their bounds preconditions
are unchecked, and portable code does not depend on the reference's binary layout.

## Coroutine execution

`io::async_runtime` runs the scheduler and delivers native I/O completions.
`ON(runtime) RUN operation(...)` returns a future. Nested coroutine calls and
`GO` operations retain the current runtime. Destruction drains scheduled
coroutines and accepted I/O before joining the workers. External submissions
end before destruction.

```quxlang
::read_block FUNCTION(@source io::file_ref, @buffer io::buffer_ref) ASYNC: VOID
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

The constructor accepts `@workers`, `@file_workers`, and `@entries`. The default
scheduler size is the number of online logical processors. The default file
worker limit is 2, and the default capacity of each Linux io_uring is 256
entries. The scheduler requires a positive worker count. The epoll, kqueue and Windows
backends require a positive file worker limit. A Linux runtime using io_uring
accepts a limit of zero and can then start one fallback worker. Explicit
`submit_read_bytes`, `submit_read_bytes_partial`, `submit_write_bytes`, and
`submit_write_bytes_partial` calls return futures with the logical results of
their corresponding byte-transfer methods.

## Platform selection

macOS uses kqueue for readiness and native AIO where supported. Windows uses
an I/O completion port for overlapped operations. Linux uses io_uring when
enabled and available, with epoll as a fallback. The Boolean
`io::linux_use_io_uring` option defaults to `TRUE`. Setting it to `FALSE`
selects epoll directly.

```yaml
io:
  source: io
  options:
    linux_use_io_uring: false
```

The numeric option `io::async_io_batch_idle_threshold` sets the number of
milliseconds of uninterrupted worker activity required for io_uring batching.
The default is 10. A worker flushes a partial batch before waiting. On wake
it starts a fresh interval and submits each operation immediately until the
threshold is reached. Zero enables batching from the first local submission.
The batch size is at most 64 requests and cannot exceed the ring capacity.
An available reaper tries to submit pending entries on every ring before
dispatching callbacks on each periodic pass. It schedules the next pass
after 1 ms if a peer is running an activation and after 5 ms otherwise.
