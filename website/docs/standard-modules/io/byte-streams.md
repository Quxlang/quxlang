# Byte streams and UTF-8

Module `io` · source files `byte_stream.qxs` and `utf8.qxs`

The byte reader consumes a [byte range](buffer-ref.md). The byte
writer owns its output and reuses storage across calls to `clear()`.
All sizes and offsets count bytes. The [`compress` module](../compress/index.md)
appends gzip members and zlib streams to a byte writer.

## `io::byte_reader`

```quxlang
::byte_reader STRUCT
.CONSTRUCTOR FUNCTION(@input buffer_const_ref)
.remaining FUNCTION() CONST: SZ
.peek_byte FUNCTION(@ARG:value WRITE& BYTE) CONST: BOOL
.read_byte FUNCTION(@ARG:value WRITE& BYTE) MUT: BOOL
.read FUNCTION(@buffer buffer_ref) MUT: SZ
.take FUNCTION(@ARG:count SZ) MUT: buffer_const_ref
.number FUNCTION(@ARG:width SZ) MUT: U64
.vector FUNCTION(@ARG:width SZ) MUT: buffer_const_ref
```

The source storage must outlive the reader and all returned views.
`read(@buffer destination)` copies the smaller of the unread byte count
and the destination size. It advances by the number of bytes copied and
returns that count. Zero indicates the end of input. An empty destination
throws `io::invalid_transfer_size`.
`peek_byte(value)` and `read_byte(value)` supply the next byte and return `TRUE`. Only `read_byte` advances the cursor. At end of input both supply zero and return `FALSE`.
`remaining()` reports the unread byte count. `take(count)` advances by
`count` and returns the selected subrange. It throws `io::unexpected_eof`
before advancing if the field is incomplete.

`number(width)` decodes an unsigned big-endian integer. `vector(width)`
reads a length of that width followed by the specified bytes. When the
length exceeds the remaining input, the reader throws `io::unexpected_eof`
after consuming the length prefix. This includes lengths that exceed the
range of `SZ`. Byte access, subranges and fixed-width decoding have constant cost. Copying into a destination takes linear time in the number of bytes copied.

The methods `skip(count)`, `read_until(@ARG field, @delimiter byte, @max_bytes limit)` and `read_line(@ARG line, @max_bytes limit)` follow the [buffered reader contracts](buffered-io.md#reader-position). The optional bound excludes the delimiter. The first byte beyond the bound is available after `io::read_limit_exceeded`.

## Stream transfers

`io::read_all(@input reader, @max_bytes limit)` returns an owning `io::buffer`. The function stops at EOF or after reading the optional `SZ` limit. It never consumes an extra byte to test for EOF at the limit. `io::read_file` uses the same transfer for a path.

`io::copy_stream(@input reader, @output writer, @max_bytes limit)` returns the `U64` count of bytes copied. The optional `U64` limit defaults to the largest representable count. The function uses 16,384 bytes of automatic storage by default. The overload with `@scratch storage` uses a caller-provided `io::buffer_ref`. An empty scratch range raises `io::invalid_transfer_size`.

Both operations accept readers with `read(@buffer destination)` or `read_bytes_partial(@buffer_ref destination, @read_count count)`. Each read returns a byte count and zero indicates EOF. A short nonzero read permits further reads. The destination of a copy provides `write_bytes(@buffer_ref bytes)` or `write(bytes)` and completes each block or raises an exception. A failure can leave the input ahead of the output. Files, connected streams, pipes and in-memory byte readers and writers can participate directly. Both functions support synchronous and asynchronous calls when their arguments support those calls.

## `io::byte_writer`

| Member | Effect |
| --- | --- |
| `size()` | Returns the number of initialized output bytes as `SZ`. |
| `reserve(capacity)` | Provides space for at least the requested number of bytes. |
| `take()` | The operation transfers the initialized prefix to an owning `io::buffer` and resets the writer to empty storage. It invalidates views into the writer. |
| `clear()`, `truncate(size)` | Sets the output length to zero or discards a suffix. Neither operation erases discarded storage. |
| `bytes()`, `writable()` | Returns a `buffer_const_ref` or `buffer_ref` covering the output. |
| `extend(count)` | Appends zero bytes and returns a mutable view of the new region. |
| `extend_for_overwrite(@ARG count, @prefix bytes)` | Appends the optional prefix, adds `count` bytes and returns a mutable view of those bytes. The caller fills the view or truncates the unwritten suffix before reading the output. |
| `write_byte(value)`, `write(source)` | Appends one `BYTE` or a `buffer_const_ref`. |
| `write(@offset offset, @size size)` | Appends a copy of `size` bytes starting at `offset` within the current output. Both arguments have type `SZ`. |
| `number(@value value, @width width)` | Appends a `U64` value using the indicated big-endian width. |
| `vector(@value bytes, @width width)` | Writes the byte count followed by the supplied range. |
| `write_unsigned(@ARG value, @prefix bytes)`, `write_signed(value)` | Appends an ASCII decimal `U64` or `I64`. The unsigned form accepts an optional prefix before the first digit. |

`write(source)` requires a source range independent of the writer's storage.
The offset overload supports copying within the writer even when the
append grows the allocation. Reallocation,
movement or destruction can invalidate range views. A discarded suffix
must no longer be accessed through an earlier view. Appending a range has
amortized linear cost in its size. A reallocation additionally moves the
existing storage. Clearing and truncation have constant cost.

Both types accept integer widths from one through eight bytes.
`io::invalid_transfer_size` reports invalid widths, output integers that
exceed their width, truncation beyond the current size or a copy outside
the current output.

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
