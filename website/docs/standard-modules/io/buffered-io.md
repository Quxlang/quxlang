# `io::buffered_writer`, `io::buffered_reader`, and standard streams

Module `io` · source file `buffered_io.qxs`

The buffered I/O facilities transfer bytes between a program and a file through
a fixed buffer of 16,384 bytes that is stored inside the buffering object.
`io::buffered_writer` collects output bytes and writes them to the file in
large transfers, and `io::buffered_reader` reads ahead from the file and
supplies single bytes and lines. Both types reference an
[`io::file_ref`](file-ref.md) and never close the file. The functions
`io::standard_output`, `io::standard_input` and `io::standard_error` return file references for
the standard streams of the process. [`io::printf`](print.md) provides
formatted output without an explicit writer object.

## Summary

| Entity | Description |
| --- | --- |
| [`standard_output`](#standard_output) | Returns a file reference for the standard output of the process. |
| [`standard_error`](#standard_error) | Returns a file reference for the standard error stream. |
| [`standard_input`](#standard_input) | Returns a file reference for the standard input of the process. |
| [`buffered_writer`](#buffered_writer) | Buffers output bytes for a file managed by the caller. |
| [`buffered_reader`](#buffered_reader) | Reads bytes and lines from a file managed by the caller. |

File transfers propagate `io::operation_cancelled` on native cancellation and `io::transfer_failure` on other native failures. A nonempty write that makes zero progress throws `io::incomplete_write`.

## Terminal detection

`io::is_terminal(@file reference)` checks whether an [`io::file_ref`](file-ref.md) supports terminal settings. A failed query returns `FALSE`. The [`terminal` module](../terminal/index.md) supplies modes, key decoding and control sequences.

`io::terminal_size(@file reference)` reports the visible grid of an output terminal. The file defaults to `io::standard_output()`. The result is an `io::terminal_dimensions` with `U16` fields `rows`, `columns`, `pixel_width` and `pixel_height`. A terminal without pixel information reports zero in both pixel fields. A failed query raises `io::filesystem_failure`.

## Standard stream functions

### `standard_output`

```quxlang
::standard_output INCLUDE_IF(OS_IS_MACOS || OS_IS_BSD || OS_IS_LINUX)
  FUNCTION(): io::file_ref                              // (1)
::standard_output INCLUDE_IF(OS_IS_WINDOWS)
  FUNCTION(): io::file_ref                              // (2)
```

1. Returns a file reference to descriptor 1.
2. Returns a file reference for the handle that
   `system::windows::get_std_handle(@kind -11)` returns.

**Return value**: A non-owning [`io::file_ref`](file-ref.md). The
reference does not close the stream when the reference is destroyed.

**Target restrictions**: The function is declared only when `OS_IS_MACOS`,
`OS_IS_BSD`, `OS_IS_LINUX`, or `OS_IS_WINDOWS` is true. The function is not declared for JVM
targets.

### `standard_input`

```quxlang
::standard_input INCLUDE_IF(OS_IS_MACOS || OS_IS_BSD || OS_IS_LINUX)
  FUNCTION(): io::file_ref                              // (1)
::standard_input INCLUDE_IF(OS_IS_WINDOWS)
  FUNCTION(): io::file_ref                              // (2)
```

1. Returns a file reference to descriptor 0.
2. Returns a file reference for the handle that
   `system::windows::get_std_handle(@kind -10)` returns.

**Return value**: A non-owning [`io::file_ref`](file-ref.md).

**Target restrictions**: The restrictions of
[`standard_output`](#standard_output) apply.

### `standard_error`

`io::standard_error()` returns a non-owning [`io::file_ref`](file-ref.md) for descriptor 2 on POSIX targets or for the Windows handle from `system::windows::get_std_handle(@kind -12)`. The target restrictions of [`standard_output`](#standard_output) apply.

## `io::buffered_writer` { #buffered_writer }

```quxlang
::buffered_writer STRUCT MOVE_ONLY
```

A `buffered_writer` appends bytes to an internal buffer of 16,384 bytes and
transfers the buffer to the file when the buffer is full or when `flush` is
called. The type is move-only. The buffer is part of the object, so a writer
occupies more than 16 KiB of storage and performs no heap allocation.

The type declares no destructor. Bytes that remain in the buffer when the
writer is destroyed are discarded; a program calls [`flush`](#flush) before
the end of the lifetime of the writer to transfer them.

| Member | Description |
| --- | --- |
| [`CONSTRUCTOR`](#buffered_writer-constructor) | References a file. |
| [`flush`](#flush) | Writes all pending bytes to the file. |
| [`write_byte`](#write_byte) | Appends one byte. |
| [`write`](#write) | Appends a string constant or a byte array, or writes a byte range directly. |
| [`write_unsigned`](#write_unsigned) | Appends the decimal representation of a `U64`. |
| [`write_signed`](#write_signed) | Appends the decimal representation of an `I64`. |
| [`write_fixed`](#write_fixed) | Appends an `F64` in fixed decimal notation. |

### `CONSTRUCTOR` { #buffered_writer-constructor }

```quxlang
.CONSTRUCTOR FUNCTION(@EXPLICIT:file io::file_ref)
```

The constructor stores `file` and creates an empty buffer. The writer does not
assume responsibility for closing the file. The argument is named `EXPLICIT`:
a writer is constructed with
`VAR output io::buffered_writer :(@EXPLICIT io::standard_output());` or with
the explicit conversion `file AS io::buffered_writer`.

**Preconditions**: The file that `file` refers to remains open for as long as
the writer transfers bytes to it.

### `flush`

```quxlang
.flush FUNCTION() MUT
```

The function writes all pending bytes to the file. A native write that
transfers only part of the pending bytes is followed by further writes until
the buffer is empty.

A failed flush propagates the file transfer exception. A zero-byte write of a nonempty range throws `io::incomplete_write`. A subsequent flush resumes at the first unwritten byte.

### `write_byte`

```quxlang
.write_byte FUNCTION(@ARG:value BYTE) MUT
```

The function appends `value` to the buffer. The function flushes a full buffer
before it stores the byte, and flushes again when the stored byte fills the
buffer.

**Exceptions**: The function propagates the exception of [`flush`](#flush).
When the flush that precedes storage fails, `value` is not appended. When the
flush that follows storage fails, `value` remains in the buffer.

### `write`

```quxlang
.write FUNCTION(@ARG:text STRING_CONSTANT) MUT           // (1)
.write FUNCTION(@ARG:text CONST& std::dynarr#BYTE) MUT        // (2)
.write FUNCTION(@ARG:bytes CONST& io::buffer_const_ref) MUT    // (3)
```

1. Appends every byte of a string constant with [`write_byte`](#write_byte).
2. Appends every byte of a [`std::dynarr#BYTE`](../std/dynarr.md) with
   [`write_byte`](#write_byte).
3. Flushes the pending bytes and then writes the byte range that `bytes`
   designates directly to the file, without copying the range into the buffer.
   Partial transfers are continued until the complete range is written.

**Parameters**: For (3), `bytes` is an
[`io::buffer_const_ref`](buffer-ref.md) whose storage remains alive during the
call.

All three overloads propagate exceptions from `flush`. Overload (3) also propagates exceptions from writing the supplied range.

### `write_unsigned`

```quxlang
.write_unsigned FUNCTION(@ARG:value U64) MUT
```

The function appends the decimal digits of `value` without leading zeroes.

**Exceptions**: The function propagates the exception of [`flush`](#flush).

### `write_signed`

```quxlang
.write_signed FUNCTION(@ARG:value I64) MUT
```

The function appends the decimal representation of `value`. A negative value
is preceded by `-`. The minimum value of `I64` is formatted correctly.

**Exceptions**: The function propagates the exception of [`flush`](#flush).

### `write_fixed`

```quxlang
.write_fixed FUNCTION(@value F64, @precision SZ) MUT
```

The function appends `value` in fixed decimal notation: an optional `-`, the
integer digits, and, when `precision` is nonzero, a decimal point followed by
exactly `precision` fractional digits.

**Parameters**: `value` is a finite value. `precision` is the number of
fractional digits, from zero through eighteen.

The function rounds the exact binary64 value to the requested number of
fractional digits. Halfway values round away from zero.
`write_fixed(@value 0.375, @precision 2)` appends `0.38`. A negative value
that rounds to zero retains its sign, as in `-0.00`.

**Exceptions**: The function throws the `I32` value `1` before appending any
bytes when `precision` exceeds eighteen, when `value` is nonfinite, or when
its magnitude is at least 2^64. The function also propagates the exception of
[`flush`](#flush).

## `io::buffered_reader` { #buffered_reader }

```quxlang
::buffered_reader STRUCT MOVE_ONLY
```

A `buffered_reader` reads up to 16,384 bytes from the file in one transfer and
supplies the bytes from its internal buffer. The type is move-only, stores the
buffer inside the object, and performs no heap allocation. The reader requests
more bytes from the file only when the buffer is exhausted.

| Member | Description |
| --- | --- |
| [`CONSTRUCTOR`](#buffered_reader-constructor) | References a file. |
| [`buffered`, `peek_byte`, `read` and `skip`](#reader-position) | Inspect and transfer a prefix of the stream. |
| [`read_until`](#read_until) | Reads through a chosen delimiter. |
| [`read_byte`](#read_byte) | Supplies the next byte. |
| [`read_line`](#read_line) | Supplies the bytes that precede the next linefeed. |

### `CONSTRUCTOR` { #buffered_reader-constructor }

```quxlang
.CONSTRUCTOR FUNCTION(@EXPLICIT:file io::file_ref)
```

The constructor stores `file` and creates an empty buffer. The reader does not
assume responsibility for closing the file. A reader is constructed with
`VAR input io::buffered_reader :(@EXPLICIT io::standard_input());`.

**Preconditions**: The file that `file` refers to remains open for as long as
the reader transfers bytes from it.

### `read_byte`

```quxlang
.read_byte FUNCTION(@ARG:value WRITE& BYTE) MUT: BOOL
```

The function stores the next byte of the file in `value`. When the buffer is
exhausted, the function first reads up to 16,384 bytes from the file.

**Parameters**: `value` receives the byte. At end of file, `value` receives
zero.

**Return value**: `TRUE` when a byte was supplied, and `FALSE` at end of file,
which is a successful transfer of zero bytes.

The function propagates the file transfer exception when a refill fails.

### Reader position { #reader-position }

`buffered()` returns the count of unread bytes in the read-ahead buffer. `peek_byte(value)` has the output and EOF conventions of `read_byte` and leaves the logical position unchanged.

`read(@buffer destination)` copies one available prefix into a nonempty `io::buffer_ref`. It returns the number of bytes delivered, or zero at EOF. An empty destination raises `io::invalid_transfer_size`. The reader can bypass its internal buffer when it holds no unread data and the destination can hold at least 16,384 bytes.

`skip(count)` consumes up to `count` bytes and returns the number consumed. A short count indicates EOF.

### `read_until`

`read_until(@ARG field, @delimiter byte, @max_bytes limit)` clears the output, appends bytes preceding the delimiter and consumes the delimiter. The output supplies `clear()`, `size()` and `push_back(byte)`. A delimiter or a nonempty final field returns `TRUE`. An immediate EOF returns `FALSE`.

The optional `SZ` limit bounds the number of data bytes and defaults to the maximum value of `SZ`. A field exactly at the limit can end with the delimiter or EOF. An additional data byte raises `io::read_limit_exceeded`. The output contains the complete prefix through the limit and the next byte is available to a subsequent read.

### `read_line`

```quxlang
.read_line FUNCTION(@ARG:line MUT& AUTO, @max_bytes SZ DEFAULT((0 AS SZ) #!!)) MUT: BOOL
```

The operation follows [`read_until`](#read_until) with a line feed as delimiter. The destination can be a `std::string` or an `io::buffer`. A carriage return is ordinary data. An empty line terminated by a line feed returns `TRUE` with an empty destination.

## Target restrictions

`buffered_writer` and `buffered_reader` carry no `INCLUDE_IF` condition; both
types depend on the `read` and `write` member functions of
[`io::file_ref`](file-ref.md) for the target. `standard_output`, `standard_error` and
`standard_input` are declared only for Linux, BSD, macOS, and Windows targets. The
unit test of partial-transfer recovery in `buffered_writer` runs only on macOS
targets.

## Example

```quxlang
--8<-- "example-programs/reference-programs/buffered_io_example/main.qxs"
```

Output:

```text
--8<-- "example-programs/reference-programs/buffered_io_example/expected-output.txt"
```

## See also

- [`io::printf` and `io::print`](print.md)
- [`std::dynarr`](../std/dynarr.md)
- [`std::byte_regex`](../std/byte-regex.md)
- [`io::file_ref`](file-ref.md)
- [`io::buffer_ref` and `io::transfer_result`](buffer-ref.md)
- [`io::io_descriptor_ref`](io-descriptor-ref.md)
- [Target Availability](../../reference/availability-and-targets.md)
- [Exception Handling](../../reference/exceptions.md)
