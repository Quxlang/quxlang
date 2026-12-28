# `io::buffer_ref`, `io::buffer_const_ref`, and `io::transfer_result`

Module `io` · source files `byte_transfer.qxs` and `filesystem.qxs`

`io::buffer_ref` is a non-owning reference to a contiguous range of mutable
bytes. Its range semantics are similar to `std::span#BYTE`, but its representation
may use a platform-specific layout optimized for I/O operations. Portable code
does not depend on a particular binary layout or assume layout compatibility
with a span. The current implementation stores a pointer and a byte count.

`io::buffer_const_ref` provides a constant view of a byte range. It can reference mutable or constant storage and does not permit writing through its pointer. Its representation has the same platform-layout contract.

Either reference can designate an entire buffer or a subrange of its storage.
`subrange` creates another reference without allocating storage or copying bytes.
The referenced storage remains alive until every operation using the reference
completes.

Low-level transfers in the `io` and [`net`](../net/index.md) modules accept a
`buffer_ref`. `io::transfer_result` reports the outcome of one native file
transfer. A `read_bytes` call with `@buffer_ref` returns `VOID`, and its optional `@read_count` reports the transferred count. An allocating read returns an owned buffer. Writes return byte counts. These operations report failures through exceptions.

`io::buffer` owns a dynamic array of bytes. Two owners compare their live
bytes with [`content_equals`](../std/dynarr.md#content_equals).
`io::buffer_ref(@buffer bytes)` provides mutable access to an owner.
`io::buffer_const_ref(@buffer bytes)` provides read-only access to a mutable
or constant owner. Resizing, moving or destroying the owner can invalidate
either view. The [byte-transfer members](async-runtime.md#byte-transfers)
take both owners and views by value.

## Declaration

```quxlang
::buffer_ref STRUCT
::buffer_const_ref STRUCT
::transfer_result STRUCT
```

All three structures are declared on every target, carry no struct modifier, and are
copyable. Copying either buffer reference copies the pointer and the size. The copy
refers to the same storage.

## `io::buffer_ref`

### Data members

```quxlang
.data VAR MUT=>>BYTE;
.size VAR SZ;
```

| Member | Description |
| --- | --- |
| `data` | Pointer to the first byte of the referenced range. |
| `size` | Number of bytes in the referenced range. |

The referenced range is `data[0]` through `data[size - 1]`. Both members are
public and assignable.

### `CONSTRUCTOR`

```quxlang
.CONSTRUCTOR FUNCTION(@data MUT=>>BYTE, @size SZ)
.CONSTRUCTOR FUNCTION(@buffer:bytes MUT& buffer)
```

The pointer constructor references `size` bytes beginning at `data`. The
caller supplies a valid range. The owner constructor references exactly the
initialized bytes of `bytes` without allocating or copying storage. An
empty owner produces a null pointer and a size of zero, as does default
initialization. Both constructors require the storage to stay alive through
completion of each operation that uses the view.

Read operations accept `buffer_ref` as a mutable destination. Write operations accept `buffer_const_ref` as a source. A mutable view implicitly converts to a constant view without copying bytes.

### `subrange`

```quxlang
.subrange FUNCTION(@offset SZ, @size SZ) CONST: buffer_ref
.subrange FUNCTION(@offset SZ) CONST: buffer_ref
```

`subrange(@offset offset, @size size)` returns a reference to the `size` bytes
beginning at `offset` within the current range. `subrange(@offset offset)` returns
a reference to all remaining bytes. Offsets are relative to the current
reference, including when it already designates a subrange.

**Preconditions**: `offset` does not exceed the current range size. For the
two-argument overload, the requested size does not exceed the current size minus
`offset`. Violating either precondition produces undefined behavior. The
functions perform no bounds checking and do not clamp the requested range.

An offset equal to the current size is valid for an empty subrange. A
default-initialized empty reference supports `subrange(@offset 0)` and
`subrange(@offset 0, @size 0)`.

The original reference is unchanged. The returned reference shares the same
storage lifetime and invalidation conditions; destroying either reference does
not release the storage. Both overloads have constant complexity and allocate
no storage.

```quxlang
VAR whole := io::buffer_ref(@buffer bytes);
VAR payload := whole.subrange(@offset 4, @size 12);
VAR remainder := payload.subrange(@offset 3);
```

The example requires `bytes` to contain at least 16 bytes. `payload` references
bytes 4 through 15, and `remainder` references bytes 7 through 15 of the same
storage.

### `write_unsigned`

```quxlang
.write_unsigned FUNCTION(@ARG:value U64) CONST: SZ
```

The method writes the decimal digits of `value` at the beginning of the
range and returns the number of bytes written. It writes one digit for zero
and leaves the remaining bytes untouched. If the digits exceed the range,
the method throws `io::invalid_transfer_size` before writing any bytes.

### `content_equals`

```quxlang
.content_equals FUNCTION(@ARG:other buffer_const_ref) CONST: BOOL
```

Both mutable and constant references provide this member. It compares the
lengths and each byte, including embedded zeros. Empty ranges compare equal.
The operation allocates no storage and stops at the first difference. Its
worst-case cost is linear in the shorter length. The comparison of
authentication tags uses [`crypto::equal_bytes`](../crypto/index.md).

## `io::buffer_const_ref`

```quxlang
.data VAR CONST=>>BYTE;
.size VAR SZ;
.CONSTRUCTOR FUNCTION()
.CONSTRUCTOR FUNCTION(@buffer:bytes CONST& buffer)
.CONSTRUCTOR FUNCTION(@OTHER STRING_CONSTANT)
.CONSTRUCTOR FUNCTION(@OTHER CONST& std::string)
.CONSTRUCTOR FUNCTION(@OTHER std::string_view)
.CONSTRUCTOR FUNCTION(@data CONST=>>BYTE, @size SZ)
.CONSTRUCTOR FUNCTION(@OTHER CONST& buffer_ref)
.content_equals FUNCTION(@ARG:other buffer_const_ref) CONST: BOOL
.subrange FUNCTION(@offset SZ, @size SZ) CONST: buffer_const_ref
.subrange FUNCTION(@offset SZ) CONST: buffer_const_ref
```

`data` permits reading the referenced bytes. The owner constructor,
pointer-and-size constructor,
default initialization, and subrange operations have the same range, lifetime,
and bounds contracts as `buffer_ref`. Subranges retain constant access.
The `STRING_CONSTANT` constructor references the entire literal, including
embedded zeros. The string and string-view constructors reference the complete current byte range without copying it. The source storage must outlive the reference. The [content comparison](#content_equals) accepts a literal
through this conversion.

The converting constructor copies the range from a mutable `buffer_ref`. The
conversion is implicit. The reverse conversion is unavailable, and read
operations reject a `buffer_const_ref` destination. Constant access through this
reference does not prevent another mutable reference from modifying the storage;
concurrent operations still require appropriate synchronization.

## `io::transfer_result`

### Data members

```quxlang
.size VAR SZ;
.succeeded VAR BOOL;
.error VAR U32;
```

| Member | Description |
| --- | --- |
| `size` | Number of bytes transferred by a successful operation. |
| `succeeded` | `TRUE` when the native transfer succeeded. |
| `error` | Native diagnostic code for an unsuccessful transfer when available. A successful transfer stores zero. |

A default-initialized `transfer_result` has `size` equal to zero and `succeeded`
equal to `FALSE`.

`require_success()` returns on success. For a native cancellation it throws `io::operation_cancelled`. Other unsuccessful results throw `io::transfer_failure`, whose `code` member preserves the native diagnostic. Native operation objects apply this check on result retrieval. Public `read_bytes` call with `@buffer_ref` calls return `VOID`, allocating reads return buffers, and writes return byte counts. These calls expose failures through exceptions.

A successful transfer can move fewer bytes than the buffer holds. A successful
read of zero bytes into a nonempty buffer denotes end of file. A caller that
requires the complete range repeats the operation with
`remaining.subrange(@offset result.size)` to reference the bytes not yet
transferred.

## Example

The program reads from `/dev/zero` into the first two bytes of a four-byte
array and then reads through a closed owner.

```quxlang
--8<-- "example-programs/reference-programs/transfer_buffer/main.qxs"
```

Output on macOS ARM64:

```text
--8<-- "example-programs/reference-programs/transfer_buffer/expected-output.txt"
```

## See also

- [`io::file_ref`](file-ref.md)
- [`io::file`](file.md)
- [`io::async_runtime`](async-runtime.md)
- [`io::buffered_writer` and `io::buffered_reader`](buffered-io.md)
- [Pointers](../../reference/pointers.md)
