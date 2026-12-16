# Byte streams and UTF-8

Module `io` · source files `byte_stream.qxs` and `utf8.qxs`

The byte reader consumes a borrowed [byte range](buffer-ref.md). The byte
writer owns its output and reuses storage across calls to `clear()`.
All sizes and offsets count bytes.

## `io::byte_reader`

```quxlang
::byte_reader STRUCT
.CONSTRUCTOR FUNCTION(@input buffer_const_ref)
.remaining FUNCTION() CONST: SZ
.read FUNCTION(@buffer buffer_ref) MUT: SZ
.take FUNCTION(@ARG:count SZ) MUT: buffer_const_ref
.number FUNCTION(@ARG:width SZ) MUT: U64
.vector FUNCTION(@ARG:width SZ) MUT: buffer_const_ref
```

The source storage must outlive the reader and all borrowed results.
`read(@buffer destination)` copies the smaller of the unread byte count
and the destination size. It advances by the number of bytes copied and
returns that count. Zero indicates the end of input. An empty destination
throws `io::invalid_transfer_size`.
`remaining()` reports the unread byte count. `take(count)` advances by
`count` and returns the selected subrange. It throws `io::unexpected_eof`
before advancing if the field is incomplete.

`number(width)` decodes an unsigned big-endian integer. `vector(width)`
reads a length of that width followed by the specified bytes. When the
length exceeds the remaining input, the reader throws `io::unexpected_eof`
after consuming the length prefix. This includes lengths that exceed the
range of `SZ`. All operations have constant cost.

## `io::byte_writer`

| Member | Effect |
| --- | --- |
| `size()` | Returns the number of initialized output bytes as `SZ`. |
| `reserve(capacity)` | Provides space for at least the requested number of bytes. |
| `clear()`, `truncate(size)` | Sets the output length to zero or discards a suffix. Neither operation erases discarded storage. |
| `bytes()`, `writable()` | Borrows a `buffer_const_ref` or `buffer_ref` covering the output. |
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
movement or destruction can invalidate borrowed ranges. A discarded suffix
must no longer be accessed through an earlier borrow. Appending a range has
amortized linear cost in its size. A reallocation additionally moves the
existing storage. Clearing and truncation have constant cost.

Both types accept integer widths from one through eight bytes.
`io::invalid_transfer_size` reports invalid widths, output integers that
exceed their width, truncation beyond the current size or a copy outside
the current output.

## `io::write_gzip`

```quxlang
::write_gzip FUNCTION(@input buffer_const_ref, @output MUT& byte_writer)
```

The function appends one [gzip member](https://www.rfc-editor.org/rfc/rfc1952)
with a [fixed Huffman DEFLATE block](https://www.rfc-editor.org/rfc/rfc1951#section-3.2.6).
Input storage must be independent of the destination. An empty input
produces a complete member. The trailer contains the CRC-32 of the input
and its byte count modulo 2³², both in little-endian order.
Eight precomputed CRC tables advance the checksum by eight input
bytes per iteration.

The encoder considers one previous position for each four-byte sequence
using an 8 KiB table. It verifies matches within the 32 KiB window before
emitting a length and distance. The encoder reserves space for the
longest literal encoding and trims the output to the encoded length.
Encoding takes linear time in the input
size and constant working storage in addition to the output.

## Unicode scalars

```quxlang
::read_utf8 FUNCTION(@input buffer_const_ref, @position MUT& SZ): U32
::write_utf8 FUNCTION(@scalar U32, @output MUT& byte_writer)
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
