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
.take FUNCTION(@ARG:count SZ) MUT: buffer_const_ref
.number FUNCTION(@ARG:width SZ) MUT: U64
.vector FUNCTION(@ARG:width SZ) MUT: buffer_const_ref
```

The source storage must outlive the reader and all borrowed results.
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
| `write_byte(value)`, `write(source)` | Appends one `BYTE` or a `buffer_const_ref`. |
| `write(@offset offset, @size size)` | Appends a copy of `size` bytes starting at `offset` within the current output. Both arguments have type `SZ`. |
| `number(@value value, @width width)` | Appends a `U64` value using the indicated big-endian width. |
| `vector(@value bytes, @width width)` | Writes the byte count followed by the supplied range. |
| `write_unsigned(value)`, `write_signed(value)` | Appends an ASCII decimal `U64` or `I64`. |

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

## Unicode scalars

```quxlang
::read_utf8 FUNCTION(@input buffer_const_ref, @position MUT& SZ): U32
::write_utf8 FUNCTION(@scalar U32, @output MUT& byte_writer)
```

`read_utf8` reads one complete Unicode scalar and updates the cursor on
success. `write_utf8` appends the shortest UTF-8 encoding. Invalid input,
incomplete sequences, overlong encodings and surrogate code points throw
`io::invalid_unicode`. Each operation processes at most four bytes.
