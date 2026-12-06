# `io::buffer_ref`, `io::buffer_const_ref`, and `io::transfer_result`

Module `io` · source file `filesystem.qxs`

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
transfer. A borrowed `read_bytes` returns `VOID`, and its optional `@read_count` reports the transferred count. An allocating read returns an owned buffer. Writes return byte counts. These operations report failures through exceptions.

`io::buffer` owns a dynamic array of bytes. `io::borrow_buffer(@buffer bytes)` returns `buffer_ref` for a mutable buffer reference and `buffer_const_ref` for a constant buffer reference. Resizing, moving, or destroying the owner can invalidate that view. The byte-transfer members take both owners and views by value. [Byte transfers](async-runtime2.md#byte-transfers)

## Declaration

```quxlang
::buffer_ref STRUCT
::buffer_const_ref STRUCT
::transfer_result STRUCT
```

All three structures are declared on every target, carry no struct modifier, and are
copyable. Copying either buffer reference copies the pointer and the size; the copy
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
```

Creates a reference to the `size` bytes that begin at `data`.

**Parameters**: `data` points to the first byte of the range. `size` is the
number of bytes in the range. A `size` of zero denotes an empty range.

**Preconditions**: the storage that `data` designates contains at least `size`
bytes. The storage remains alive for every operation that uses the reference;
for an asynchronous operation, the storage remains alive until the operation
completes. The constructor performs no validation.

The source declares no other constructor. Default initialization produces an
empty reference with a null `data` pointer and a `size` of zero.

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
VAR whole := io::borrow_buffer(@buffer bytes);
VAR payload := whole.subrange(@offset 4, @size 12);
VAR remainder := payload.subrange(@offset 3);
```

The example requires `bytes` to contain at least 16 bytes. `payload` references
bytes 4 through 15, and `remainder` references bytes 7 through 15 of the same
storage.

## `io::buffer_const_ref`

```quxlang
.data VAR CONST=>>BYTE;
.size VAR SZ;
.CONSTRUCTOR FUNCTION(@data CONST=>>BYTE, @size SZ)
.CONSTRUCTOR FUNCTION(@OTHER CONST& buffer_ref)
.subrange FUNCTION(@offset SZ, @size SZ) CONST: buffer_const_ref
.subrange FUNCTION(@offset SZ) CONST: buffer_const_ref
```

`data` permits reading the referenced bytes. The pointer-and-size constructor,
default initialization, and subrange operations have the same range, lifetime,
and bounds contracts as `buffer_ref`. Subranges retain constant access.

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

`require_success()` returns on success. For a native cancellation it throws `io::operation_cancelled`. Other unsuccessful results throw `io::transfer_failure`, whose `code` member preserves the native diagnostic. Native operation objects apply this check on result retrieval. Public borrowed `read_bytes` calls return `VOID`, allocating reads return buffers, and writes return byte counts. These calls expose failures through exceptions.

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
- [`std::buffered_writer` and `std::buffered_reader`](../std/buffered-io.md)
- [Pointers](../../reference/pointers.md)
