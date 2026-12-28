# Byte streams and UTF-8

Module `io` · source files `byte_transfer.qxs`, `byte_stream.qxs`, `utf8.qxs`, `stream_transfer.qxs` and `streams.qxs`

The byte reader consumes a [byte range](#byte-storage). The byte
writer owns its output and reuses storage across calls to `clear()`.
All sizes and offsets count bytes. The [`compress` module](../compress/index.md)
appends gzip members and zlib streams to a byte writer.

Integer and length-prefix methods specify the byte order in their names.
The order is independent of the target CPU. For example, the following
code writes the value 258 twice and reads both encodings from the same buffer.

```quxlang
--8<-- "example-programs/reference-programs/byte_streams/main.qxs"
```

Both reads return the original value.

```text
--8<-- "example-programs/reference-programs/byte_streams/expected-output.txt"
```

## Byte storage

`io::buffer` is an alias for [`std::dynarr#BYTE`](../std/dynarr.md).
`io::buffer_ref` and `io::buffer_const_ref` hold a mutable
or read-only `data` pointer and a `size` in bytes. Both accept
`@data pointer, @size count` or `@buffer owner`. A read-only view can
also designate a string, a string view, a string constant or a mutable
byte view. `content_equals(other)` compares lengths and byte values.

`subrange(@offset start, @size count)` returns a view of the selected
bytes. Omitting the size selects the suffix starting at `start`. The
entire subrange must lie within the original view. The storage must be
live for every use of a view. No view extends the lifetime of its owner.

`io::decimal_size(value)` returns the number of decimal digits in a `U64`
as an `SZ`. Zero occupies one digit. `buffer_ref.write_unsigned(value)`
writes exactly that many ASCII bytes at the start of the range and returns
the count. An insufficient range raises `io::invalid_transfer_size`
before the first write.

The [buffer reference](buffer-ref.md) describes the lifetime requirements for these views.

## `io::byte_reader`

```quxlang
::byte_reader STRUCT
.CONSTRUCTOR FUNCTION(@input buffer_const_ref)
.remaining FUNCTION() CONST: SZ
.peek_byte FUNCTION(@ARG:value WRITE& BYTE) CONST: BOOL
.read_byte FUNCTION(@ARG:value WRITE& BYTE) MUT: BOOL
.read_byte FUNCTION() MUT: BYTE
.read FUNCTION(@buffer buffer_ref) MUT: SZ
.skip FUNCTION(@ARG:count SZ) MUT: SZ
.read_until FUNCTION(@ARG:result MUT& AUTO, @delimiter BYTE, @max_bytes SZ DEFAULT((0 AS SZ) #!!)) MUT: BOOL
.read_line FUNCTION(@ARG:line MUT& AUTO, @max_bytes SZ DEFAULT((0 AS SZ) #!!)) MUT: BOOL
.take FUNCTION(@ARG:count SZ) MUT: buffer_const_ref
.read_little_endian FUNCTION(@ARG:width SZ) MUT: U64
.read_big_endian FUNCTION(@ARG:width SZ) MUT: U64
.read_little_endian_prefixed_bytes FUNCTION(@ARG:width SZ) MUT: buffer_const_ref
.read_big_endian_prefixed_bytes FUNCTION(@ARG:width SZ) MUT: buffer_const_ref
```

The source storage must outlive the reader and all returned views.
`read(@buffer destination)` copies the smaller of the unread byte count
and the destination size. It advances by the number of bytes copied and
returns that count. Zero indicates the end of input. An empty destination
throws `io::invalid_transfer_size`.
`peek_byte(value)` and `read_byte(value)` supply the next byte and return `TRUE`.
Only `read_byte` advances the cursor. At the end of the input both supply zero
and return `FALSE`. The overload `read_byte()` returns the next byte directly
and throws `io::unexpected_eof` at the end of the input.
`remaining()` reports the unread byte count. `take(count)` advances by
`count` and returns the selected subrange. It throws `io::unexpected_eof`
before advancing if the field is incomplete.

`read_little_endian(width)` and `read_big_endian(width)` decode an unsigned
integer from `width` bytes. An incomplete integer raises `io::unexpected_eof`
without advancing the cursor.

`read_little_endian_prefixed_bytes(width)` and `read_big_endian_prefixed_bytes(width)`
decode a byte count from a prefix of `width` bytes and return a view of the
following bytes in their original order. An incomplete prefix leaves the cursor
at its start. If the count exceeds the remaining input, including when the count
exceeds the range of `SZ`, the reader consumes only the prefix. Both failures
raise `io::unexpected_eof`. Byte access, subranges and fixed-width decoding have
constant cost. Copying into a destination takes linear time in the number of bytes copied.

The methods `skip(count)`, `read_until(@ARG field, @delimiter byte, @max_bytes limit)` and `read_line(@ARG line, @max_bytes limit)` follow the [buffered reader contracts](buffered-io.md#reader-position). The optional bound excludes the delimiter. The first byte beyond the bound is available after `io::read_limit_exceeded`.

## `io::byte_writer`

| Member | Effect |
| --- | --- |
| `size()` | Returns the logical length as `SZ`, including space reserved by `extend_for_overwrite` for immediate use. |
| `reserve(capacity)` | Provides space for at least the requested number of bytes. |
| `take()` | The operation transfers the initialized prefix to an owning `io::buffer` and resets the writer to empty storage. It invalidates views into the writer. |
| `clear()`, `truncate(size)` | Sets the output length to zero or discards a suffix. Neither operation erases discarded storage. |
| `bytes()`, `writable()` | Returns a `buffer_const_ref` or `buffer_ref` covering the output. |
| `extend(count)` | Appends `count` bytes with value zero and returns a mutable view of the new region. |
| `extend_for_overwrite(@ARG count, @prefix bytes)` | Appends the optional prefix, adds `count` bytes and returns a mutable view of those bytes. The caller fills the view or truncates the unwritten suffix before reading, copying or relocating the output. |
| `write_byte(value)`, `write(source)` | Appends one `BYTE` or a `buffer_const_ref`. |
| `write(@offset offset, @size size)` | Appends a copy of `size` bytes starting at `offset` within the current output. Both arguments have type `SZ`. |
| `write_little_endian(@value value, @width width)` | Encodes a `U64` in `width` bytes, least significant byte first. |
| `write_big_endian(@value value, @width width)` | Encodes a `U64` in `width` bytes, most significant byte first. |
| `write_little_endian_prefixed_bytes(@value bytes, @width width)` | Writes the byte count as a little-endian integer of `width` bytes, followed by the supplied range. |
| `write_big_endian_prefixed_bytes(@value bytes, @width width)` | Writes the byte count as a big-endian integer of `width` bytes, followed by the supplied range. |
| `write_unsigned(@ARG value, @prefix bytes)`, `write_signed(value)` | Appends an ASCII decimal `U64` or `I64`. The unsigned form accepts an optional prefix before the first digit. |

The source of `write(source)`, the source of either length-prefixed write
and any `@prefix` range must occupy storage independent of the writer.
The offset overload supports copying within the writer even when the
append grows the allocation. Reallocation, movement or destruction can
invalidate range views. A discarded suffix
must no longer be accessed through an earlier view. Appending a range has
amortized linear cost in its size. A reallocation additionally moves the
existing output. Clearing and truncating retain the allocation.

The writer keeps initialized storage available for reuse. A range returned
by `extend_for_overwrite` can contain bytes from a previous write. The
underlying buffer default-constructs fresh bytes. The `extend` operation
clears the reused portion of its range and returns zeroes throughout.

Integer and length-prefix widths range from one through eight bytes.
An invalid width raises `io::invalid_transfer_size` before the reader or
writer advances. The writer raises the same exception before appending an
integer or a length that exceeds its width. Truncation beyond the current
size and a copy outside the current output also raise `io::invalid_transfer_size`.

## Unicode scalars

```quxlang
::read_utf8 FUNCTION(@input buffer_const_ref, @position MUT& SZ): U32
::write_utf8 FUNCTION(@scalar U32, @output MUT& AUTO)
```

`read_utf8` reads one complete Unicode scalar and updates the cursor on
success. `write_utf8` appends the shortest UTF-8 encoding. Invalid input,
incomplete sequences, overlong encodings and surrogate code points throw
`io::invalid_unicode`. Each operation processes at most four bytes.

## Incremental UTF-8 validation

```quxlang
::utf8_validator STRUCT
.update FUNCTION(@ARG:input buffer_const_ref) MUT
.finish FUNCTION() CONST
```

`utf8_validator.update` checks successive fragments of the same text.
A fragment may end in the middle of a scalar. The validator stores the
number and range of permitted continuation bytes and throws
`io::invalid_unicode` when a byte makes a valid encoding impossible.
`finish` throws the same exception for an incomplete final scalar. After
a successful `finish`, the validator can check another independent text.

## Transfer sizes and completion

Files, TCP connections and pipes share a read contract. The caller can
supply a mutable `@buffer_ref` or request a new buffer. An allocating read
requires one of `@max_bytes` and `@exact_bytes`. A read into existing
storage can omit both. The count options are mutually exclusive.

| Option | Selected destination size |
| --- | --- |
| Neither | The size of the supplied range. |
| `@max_bytes n` | The smaller of `n` and the supplied range size, or `n` for a new allocation. |
| `@exact_bytes n` | Exactly `n`. A smaller supplied range raises `io::invalid_transfer_size` before any I/O. |

A complete read retries short transfers until it fills the selected range.
A partial read completes after one transfer. For either form, EOF before
completion raises `io::unexpected_eof` unless the caller supplied
`@read_count`. This `WRITE& SZ` output permits early EOF and receives
the total on success, including zero for EOF at the start of a read.
A zero-size request performs no I/O. The same rules apply to the
`submit_read_bytes` and `submit_read_bytes_partial` futures.

`io::transfer_count` accepts these options and returns an `io::byte_count`.
The request retains the address of any output count. The output and the
storage of any supplied view must outlive completion. The stream adapters
copy the stream reference and request into the call.

| Adapter | Contract |
| --- | --- |
| `io::stream_read#(@partial flag)::into(@input stream, @buffer_ref view, @request request)` | The stream provides `read(@buffer range)`. The result is `SZ` for partial reads and `VOID` for complete reads. |
| `io::stream_read#(@partial flag)::allocated(@input stream, @request request)` | The result owns the received prefix. |
| `io::write_stream#(@partial flag)(@output stream, @buffer_ref view)` | The stream provides `write(@buffer range)`. A partial write reports one transfer. A complete write retries short writes and raises `io::incomplete_write` on zero progress. |
| `io::write_owned_stream#(@partial flag)(@output stream, @buffer bytes)` | The adapter owns its input for the duration of the write. Both write adapters return the transferred count as `SZ`. |

The [file interface](file-ref.md), [TCP interface](../net/socket-operations.md#tcp-byte-transfers)
and [pipe interface](../process/index.md) define the corresponding resource operations.

## Stream transfers

`io::read_all(@input reader, @max_bytes limit)` returns an owning `io::buffer`. The function stops at EOF or after reading the optional `SZ` limit. It never consumes an extra byte to test for EOF at the limit. `io::read_file` uses the same transfer for a path.

When the result has no spare capacity, the reader fills an 8 KiB
temporary buffer through successive short reads. An immediate EOF leaves
the allocation unchanged. An empty stream therefore produces an empty
buffer with zero capacity. If EOF or the byte limit ends the transfer
while the reader fills the temporary buffer, the final allocation fits
the accumulated bytes exactly.

`io::copy_stream(@input reader, @output writer, @max_bytes limit)` returns the `U64` count of bytes copied. The optional `U64` limit defaults to the largest representable count. The function uses 16,384 bytes of automatic storage by default. The overload with `@scratch storage` uses a caller-provided `io::buffer_ref`. An empty scratch range raises `io::invalid_transfer_size`.

Both operations accept readers with `read(@buffer destination)` or `read_bytes_partial(@buffer_ref destination, @read_count count)`. Each read returns a byte count and zero indicates EOF. A short nonzero read permits further reads. The destination of a copy provides `write_bytes(@buffer_ref bytes)` or `write(bytes)` and completes each block or raises an exception. A failure can leave the input ahead of the output. Files, connected streams, pipes and in-memory byte readers and writers can participate directly. Both functions support synchronous and asynchronous calls when their arguments support those calls.
