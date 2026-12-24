# `io::file_ref`

Module `io` · source file `filesystem.qxs`

`io::file_ref` references an open file. Copies refer to the same resource, and destruction does not close it. [`io::file`](file.md) supplies automatic ownership. The reference stores a native descriptor on Linux, FreeBSD, OpenBSD, macOS and Windows, or a Java `RandomAccessFile` object on JVM targets. Neither native file type stores an asynchronous runtime.

## Declaration

```quxlang
::file_ref INCLUDE_IF(OS_IS_LINUX || OS_IS_MACOS || OS_IS_BSD || OS_IS_WINDOWS) STRUCT
::file_ref INCLUDE_IF(ARCH_IS_JVM) STRUCT
```

## Member summary

| Member | Contract |
| --- | --- |
| `descriptor` | References the native descriptor on native targets. |
| `CONSTRUCTOR()` | Creates an empty reference. |
| `CONSTRUCTOR(@descriptor io_descriptor_ref)` | References a native descriptor. |
| `is_valid() CONST: BOOL` | Reports whether the stored reference is nonempty. |
| [`information() CONST: file_information`](filesystem-operations.md#descriptor-operations) | The member queries the referenced file on native targets. |
| [`truncate(@size U64 DEFAULT(0)) CONST`](filesystem-operations.md#descriptor-operations) | The member changes the file length on native targets without moving the cursor. |
| [`synchronize() CONST`](filesystem-operations.md#descriptor-operations) | The member requests synchronization of the referenced file on native targets. |
| `read_bytes` | Completes the requested destination or reports EOF according to the output-count contract. |
| `read_bytes_partial` | Reads one available prefix into caller-provided or newly allocated storage. |
| `write_bytes` | Writes the complete source range from a view or an owned buffer. |
| `write_bytes_partial` | Writes a prefix of the source range from a view or an owned buffer. |
| `close(): BOOL` | Closes the referenced resource. |

### `descriptor`

```quxlang
.descriptor VAR io_descriptor_ref;
```

The native value is available through `descriptor.native_handle()`. A copied reference retains its value after another reference closes the resource. Validity checks inspect the stored value; they do not prove that the operating system still considers the resource open.

### `read_bytes` and `write_bytes`

The following declarations show the parameter forms. Read options accept an optional size and an optional `@read_count WRITE& SZ` output. All forms accept an optional position on native targets. Write sizes are determined by the supplied range.

```quxlang
.read_bytes FUNCTION(@buffer_ref:bytes buffer_ref, @KWARGS:options ...) CONST: VOID
.read_bytes FUNCTION(@KWARGS:options ...) CONST: buffer
.read_bytes FUNCTION(@buffer_ref:bytes buffer_ref, @read_count WRITE& SZ, @KWARGS:options ...) CONST: VOID
.read_bytes FUNCTION(@read_count WRITE& SZ, @KWARGS:options ...) CONST: buffer
.read_bytes_partial FUNCTION(@buffer_ref:bytes buffer_ref, @KWARGS:options ...) CONST: SZ
.read_bytes_partial FUNCTION(@KWARGS:options ...) CONST: buffer
.write_bytes FUNCTION(@buffer_ref:bytes buffer_const_ref, @KWARGS:options ...) CONST: SZ
.write_bytes FUNCTION(@buffer:bytes buffer, @KWARGS:options ...) CONST: SZ
.write_bytes_partial FUNCTION(@buffer_ref:bytes buffer_const_ref, @KWARGS:options ...) CONST: SZ
.write_bytes_partial FUNCTION(@buffer:bytes buffer, @KWARGS:options ...) CONST: SZ
```

| Form | Storage ownership | Result |
| --- | --- | --- |
| `read_bytes(@buffer_ref view, ...)` | References the destination. | `VOID`; the optional `@read_count` receives the transferred count. |
| `read_bytes(@max_bytes size, ...)` | Allocates a new destination. | Buffer containing at most `size` bytes. |
| `read_bytes(@exact_bytes size, ...)` | Allocates a new destination. | Buffer containing the completed prefix, subject to the EOF contract. |
| `write_bytes(@buffer_ref view, ...)` | References a constant source range. | The source range size after complete transfer. |
| `write_bytes(@buffer bytes, ...)` | Accepts the source by value. | The buffer size after complete transfer. |
| `write_bytes_partial(@buffer_ref view, ...)` | References a constant source range. | Byte count from one transfer. |
| `write_bytes_partial(@buffer bytes, ...)` | Accepts the source by value. | Byte count from one transfer. |

A read never accepts an owned `@buffer` argument. An allocating read requires either `@max_bytes` or `@exact_bytes`. Both count arguments together are invalid. A read into a caller-provided buffer without a size uses the full destination range. `@max_bytes` selects the smaller of the specified size and the available storage. `@exact_bytes` requires sufficient storage for the specified size. Every `read_bytes` form repeats successful short transfers until the selected destination is filled or EOF is reached.

Without `@read_count`, EOF before completion throws `io::unexpected_eof`. With `@read_count WRITE& SZ`, EOF permits a successful short result, and the output receives the total number of bytes read. A `read_bytes` call with `@buffer_ref` returns `VOID` whether or not the output is present. The output is assigned on successful completion, including complete reads and zero-length requests. Its value is unspecified after any other failure. Supplying `@read_count` changes EOF handling for both size forms, including `@exact_bytes`; it does not permit completion after a short transfer while more input may arrive.

`read_bytes_partial` provides the same `@buffer_ref` and allocating parameter forms, with and without `@read_count`, but completes after one native transfer. Its `@buffer_ref` form returns `SZ`; its allocating form returns `buffer`. A successful short prefix is permitted. A zero-byte transfer on a nonempty destination indicates EOF and throws `io::unexpected_eof` unless `@read_count` is present. Buffered input uses this family to return available data without waiting to fill its read-ahead storage.

```quxlang
VAR count SZ;
VAR bytes := file.read_bytes(@max_bytes 4096, @read_count count);
// EOF may produce fewer than 4096 bytes. count equals bytes.size().
```

`write_bytes` repeats short transfers until every byte of the source range has been written or an exception terminates the operation. `write_bytes_partial` performs one transfer and can return a count smaller than the source size. Neither write family accepts `@max_bytes` or `@exact_bytes`. A shorter source is expressed with `view.subrange(@offset, @size)`.

Reads require a mutable `buffer_ref`. Writes accept `buffer_const_ref`, including references to constant storage. A mutable `buffer_ref` implicitly converts to a constant reference to the same range.

The `@buffer_ref` parameter is passed by value. The referenced bytes remain caller-owned, and changes to the internal range do not change the caller's view. Caller-provided storage remains valid through completion. Passing an owned buffer to a write copies or moves it according to the argument expression; the operation retains that buffer through completion.

On native targets, `@position U64` selects an absolute byte position in a seekable file. The supported range is zero through `2⁶³ − 1`. Each successive transfer requests the specified position plus the completed byte count. The equivalent `@offset` spelling remains available. A call accepts at most one of these arguments. Omitting both uses the shared file cursor. POSIX positioned transfers preserve the cursor. Linux writes to a descriptor opened with `O_APPEND` append to the file even when a position is supplied. Windows positioned calls require an overlapped handle to preserve the cursor. Synchronous Windows handles follow the operating system's file-position semantics. Cursor calls on Windows require synchronous handles.

A complete write that makes no progress throws `io::incomplete_write`. An exact read larger than a caller-provided destination throws `io::invalid_transfer_size` before I/O. A zero-length request completes without issuing a transfer.

Native cancellation throws `io::operation_cancelled`. Other native failures throw `io::transfer_failure`, whose `code` contains the platform diagnostic. A failed complete transfer can leave a completed prefix in the destination or file. The exception does not roll back that prefix. JVM I/O exceptions propagate from Java.

### Asynchronous execution

An ordinary call executes synchronously and returns its completed result. Within a coroutine controlled by `io::async_controller`, `CO_FUNCTUM_CALL` intercepts the file operation and selects the runtime's adaptation. The controller identifies the callable and preserves the same logical result type. Bound methods and explicitly specialized methods use that adaptation. `GO` captures an ordinary file call and executes it in the same I/O context. An external caller uses `submit_read_bytes`, `submit_read_bytes_partial`, `submit_write_bytes`, or `submit_write_bytes_partial`, or launches a coroutine through `ON(runtime) RUN`.

```quxlang
::read_header FUNCTION(@file io::file_ref) ASYNC: io::buffer
{
  RETURN file.read_bytes(@position 0, @exact_bytes 16);
}
```

The runtime owns backend selection and awaitable construction. File members have no runtime-taking factory overloads or controller-specific coroutine declarations. An ordinary synchronous helper's body is not recursively intercepted. Composite asynchronous algorithms must execute as coroutines or have an explicit runtime adaptation.

The resource, caller-provided storage, and any `@read_count` destination remain valid through completion. The output count may be accessed after the call resumes or its future becomes ready; concurrent access while the read is pending is invalid. Windows asynchronous positioned transfers require a handle opened with `FILE_FLAG_OVERLAPPED` and compatible completion-port association. [Runtime contract](async-runtime.md#scheduling-and-shutdown)

### `close`

```quxlang
.close FUNCTION(): BOOL
```

The member closes the referenced resource and returns the native success indication. Every outstanding operation must complete before closure. Other non-owning references become unusable even though their stored native values remain unchanged.

## JVM targets

The JVM declaration stores `.random_access_file VAR ~> java_random_access_file` and accepts that object in its constructor. Byte transfers use the same ownership and result contracts as native targets. JVM transfers operate at the shared cursor. Positioned arguments and asynchronous runtime adaptation are available only on native targets.

`size(): SZ` returns the file length with a checked conversion. `truncate()` sets the length to zero. `close(): BOOL` calls Java's `close` method and returns `TRUE` unless Java throws.

## Example

The program writes six bytes to the standard output descriptor of a POSIX
process through a non-owning reference and then attempts the same write through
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
- [`io::async_runtime`](async-runtime.md#file-call-interception)
- [`std::buffered_writer` and `std::buffered_reader`](../std/buffered-io.md)
