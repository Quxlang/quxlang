# `io::file_ref`

Module `io` · source file `filesystem.qxs`

`io::file_ref` is a non-owning reference to an open native file. The type
provides synchronous cursor-based transfers, an explicit `close` operation, and
coroutine overloads on `io::async_runtime` and `io::async_runtime2`. Copies
refer to the same native file, and destruction performs no native operation.
[`io::file`](file.md) is the corresponding owner that closes the file
automatically, and [`io::io_descriptor_ref`](io-descriptor-ref.md) is the
underlying descriptor reference without transfer operations.

## Declaration

```quxlang
::file_ref INCLUDE_IF(OS_LINUX || OS_MACOS || OS_WINDOWS) STRUCT
::file_ref INCLUDE_IF(ARCH_IS_JVM) STRUCT
```

Linux, macOS, and Windows share the native declaration. The JVM declaration
wraps a `java.io.RandomAccessFile` object. Both structures are copyable.
[JVM targets](#jvm-targets)

## Member summary

The following members exist on Linux, macOS, and Windows.

**Data members**

| Member | Description |
| --- | --- |
| [`descriptor`](#descriptor) | The borrowed native descriptor or handle. |

**Construction and observation**

| Member | Description |
| --- | --- |
| [`CONSTRUCTOR`](#constructor) | Creates an empty reference or borrows a descriptor. |
| [`is_valid`](#is_valid) | Reports whether the stored descriptor is valid. |

**Synchronous operations**

| Member | Description |
| --- | --- |
| [`read`](#read) | Reads at the current file position on the calling thread. |
| [`write`](#write) | Writes at the current file position on the calling thread. |
| [`read_bytes`, `write_bytes`](#read_bytes-and-write_bytes) | Transfer bytes using an owned buffer or a borrowed range. |
| [`close`](#close) | Closes the referenced native file. |

**Coroutine operations**

| Member | Description |
| --- | --- |
| [`read` (coroutine)](#read-and-write-coroutines) | Suspends until a positioned or cursor-based read completes. |
| [`write` (coroutine)](#read-and-write-coroutines) | Suspends until a positioned or cursor-based write completes. |
| [`read_bytes`, `write_bytes`](#read_bytes-and-write_bytes) | Suspend on pending transfers through an I/O runtime. |

## Data members

### `descriptor`

```quxlang
.descriptor VAR io_descriptor_ref;
```

The public field holds the borrowed [`io::io_descriptor_ref`](io-descriptor-ref.md).
The native value is available as `descriptor.native_handle()`.

## Member functions

### `CONSTRUCTOR`

```quxlang
.CONSTRUCTOR FUNCTION()                                      // (1)
.CONSTRUCTOR FUNCTION(@descriptor io_descriptor_ref)         // (2)
```

1. Creates an empty reference whose `descriptor` is invalid.
2. Borrows `descriptor` without acquiring ownership.

### `is_valid`

```quxlang
.is_valid FUNCTION() CONST: BOOL
```

Returns `descriptor.is_valid()`, which checks the stored native value. A
borrowed copy retains that value after the owner closes the file, so the caller
must know that the file is open before using the copy for I/O.
[Descriptor validity](io-descriptor-ref.md#is_valid)

### `read`

```quxlang
.read FUNCTION(@buffer CONST& buffer_ref, @result WRITE& transfer_result)
```

Performs one native read of at most `buffer.size` bytes at the current file
position of the descriptor and stores the outcome in `result`. The operating
system advances the file position by the number of bytes read.

**Parameters**: `buffer` designates the destination bytes. `result` receives the
[`io::transfer_result`](buffer-ref.md#iotransfer_result).

On success, `result.succeeded` is `TRUE` and `result.size` is the number of bytes transferred. A zero-byte read into a nonempty buffer indicates end of file.

Native cancellation throws `io::operation_cancelled`. Other native failures throw `io::transfer_failure` with the native diagnostic in `code`. The member assigns `result` only on success.

**Preconditions**: the storage that `buffer` designates is alive and contains
`buffer.size` bytes.

**Target restrictions**: on Linux and macOS the function makes one `read` call. On Windows the function calls `ReadFile`
without an `OVERLAPPED` structure, requests at most 4,294,967,295 bytes per
call, and stores the byte count that the call reports. A Windows handle opened
with `FILE_FLAG_OVERLAPPED` is not suitable for this synchronous function.

### `write`

```quxlang
.write FUNCTION(@buffer CONST& buffer_ref, @result WRITE& transfer_result)
```

Performs one native write of at most `buffer.size` bytes at the current file
position of the descriptor and stores the outcome in `result`. The referenced
bytes are not modified.

On success, `result.succeeded` is `TRUE` and `result.size` is the number of bytes transferred. A short write commits the reported prefix.

Native cancellation throws `io::operation_cancelled`. Other native failures throw `io::transfer_failure` with the native diagnostic in `code`. The member assigns `result` only on success.

**Target restrictions**: the Linux and macOS implementations call `write`. The
Windows implementation calls `WriteFile` under the same conditions as
[`read`](#read).

### `read_bytes` and `write_bytes`

`read_bytes(@buffer_ref view)` reads into the borrowed range and returns its byte count. An owned read, such as `read_bytes(@exact_bytes 8)`, returns an `io::buffer`. An explicit `@buffer` argument supplies that buffer by value. An owned write similarly accepts its buffer by value. A borrowed write accepts a view by value and requires the backing storage to outlive completion.

`@max_bytes` bounds one transfer. `@exact_bytes` repeats short transfers until the specified count is reached. An exact read throws `io::unexpected_end_of_data` on premature end-of-data. A nonempty exact write that makes zero progress throws `io::incomplete_write`. A borrowed range that cannot hold an exact transfer throws `io::invalid_transfer_size` before I/O. [Byte transfers](async-runtime2.md#byte-transfers)

### `close`

```quxlang
.close FUNCTION(): BOOL
```

Closes the referenced descriptor or handle with one native call.

**Return value**: `TRUE` when the native close call reports success. Closing an
empty reference or a descriptor that is already closed returns `FALSE` on Linux
and macOS.

The caller finishes all operations before closing the file and discards every borrowed copy afterwards. The operating system can reuse the stored native value. [Descriptor lifetime](io-descriptor-ref.md)

### `read` and `write` coroutines

`ON(runtime) RUN` selects the file coroutine overloads when `runtime` is
an `io::async_runtime` or an `io::async_runtime2`. Nested calls use the same
runtime. Each member takes a `buffer_ref` by constant reference and stores
its outcome in a writable `transfer_result`.

| Call | Operation |
| --- | --- |
| `file.read(@buffer buffer, @offset offset, @result result)` | Reads at byte offset `offset` and preserves the file cursor. |
| `file.write(@buffer buffer, @offset offset, @result result)` | Writes at byte offset `offset` and preserves the file cursor. |
| `file.read(@buffer buffer, @result result)` | Reads at the shared cursor on a file worker. |
| `file.write(@buffer buffer, @result result)` | Writes at the shared cursor on a file worker. |

On `async_runtime2` a positioned call awaits the native operation on macOS and
Windows or its future on Linux. A cursor call runs the transfer on a blocking
file worker. The scheduler worker can run other coroutines while a transfer is pending.
[File member coroutines](async-runtime2.md#file-member-coroutines)

On `async_runtime2`, a successful positioned or cursor transfer initializes the output argument. A nonempty read at end of file reports zero bytes. An invalid descriptor, an offset greater than `2⁶³ − 1`, or a native failure throws `io::transfer_failure`. A cancelled operation throws `io::operation_cancelled` during resumption. The legacy `async_runtime` reports an unsuccessful positioned transfer through `succeeded` and delivers native cancellation through an exception.

The file descriptor and the storage designated by `buffer` must stay valid
through resumption. Concurrent operations that use overlapping buffer
storage require external synchronization. On Windows, positioned calls
require a handle opened with `FILE_FLAG_OVERLAPPED`. The handle becomes
associated with one runtime's completion port and subsequent positioned
calls on it must use that runtime. With `async_runtime2`, synchronous
success must generate a completion packet. A cursor call requires a
synchronous handle. Platform details appear in the two runtime references.
[Platform implementations](async-context.md#platform-implementations) and
[runtime2 dispatch](async-runtime2.md#scheduling-and-shutdown).

In an ordinary function, the call forms without an offset perform the
synchronous cursor operations on the calling thread. [Read](#read) and [write](#write).

## JVM targets

On targets for which `ARCH_IS_JVM` holds, `file_ref` refers to a
`java.io.RandomAccessFile` object.

```quxlang
.random_access_file VAR ~> java_random_access_file;

.CONSTRUCTOR FUNCTION()                                                              // (1)
.CONSTRUCTOR FUNCTION(@random_access_file ~> java_random_access_file)               // (2)
.is_valid FUNCTION() CONST: BOOL                                                     // (3)
.read FUNCTION(@buffer CONST& buffer_ref, @result WRITE& transfer_result)            // (4)
.write FUNCTION(@buffer CONST& buffer_ref, @result WRITE& transfer_result)           // (5)
.size FUNCTION(): SZ                                                                 // (6)
.truncate FUNCTION()                                                                 // (7)
.close FUNCTION(): BOOL                                                              // (8)
```

1. Creates an empty reference.
2. Creates a non-owning reference to `random_access_file`.
3. Returns `TRUE` when the reference contains a Java file object.
4. Reads one byte at a time until `buffer.size` bytes are stored or the Java
   `read` method reports end of file. The result always has `succeeded` equal to
   `TRUE`; `size` is the number of bytes stored.
5. Writes all `buffer.size` bytes, one byte at a time. The result has
   `succeeded` equal to `TRUE` and `size` equal to `buffer.size`.
6. Returns the current file length in bytes. The conversion to `SZ` is checked.
7. Sets the file length to zero.
8. Calls the Java `close` method and returns `TRUE`.

Java I/O exceptions are not converted to a `transfer_result`; they propagate out
of the generated JVM program. The JVM structure has no `descriptor` field and no
coroutine overloads.

The source file also declares the external types `io::java_file` and
`io::java_random_access_file` and external procedures whose names begin with
`jvm_`. These declarations bind the Java methods that the JVM structure calls
and exist only when `ARCH_IS_JVM` holds.

## Implementation functions

```quxlang
::windows_transfer_size INCLUDE_IF(OS_WINDOWS) FUNCTION(@size SZ): U32
```

`io::windows_transfer_size` returns `size` limited to the largest `U32` value,
which is the largest byte count that `ReadFile` and `WriteFile` accept. The
Windows `read` and `write` functions use the result as the requested count.

## Example

The program writes six bytes to the standard output descriptor of a POSIX
process through a borrowed reference and then attempts the same write through
an empty reference.

```quxlang
--8<-- "example-programs/reference-programs/file_reference/main.qxs"
```

Output on macOS ARM64:

```text
--8<-- "example-programs/reference-programs/file_reference/expected-output.txt"
```

## See also

- [`io::file`](file.md)
- [`io::buffer_ref` and `io::transfer_result`](buffer-ref.md)
- [Path-based file opening](filesystem.md)
- [`io::async_runtime`](async-runtime.md)
- [`io::async_runtime2`](async-runtime2.md#file-member-coroutines)
- [`std::buffered_writer` and `std::buffered_reader`](../std/buffered-io.md)
