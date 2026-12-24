# `io::file`

Module `io` · source file `filesystem.qxs`

`io::file` is a move-only owner of one [`io::file_ref`](file-ref.md). The owner
has exclusive responsibility for closing the native file: destruction closes a
valid owned reference exactly once, a move transfers the responsibility and
leaves the source closed, and `release` returns the responsibility to the
caller. `io::file_ref` references the native file.

## Declaration

```quxlang
::file STRUCT MOVE_ONLY
```

`MOVE_ONLY` removes the copy operations. The structure stores one `file_ref` in
a `PRIVATE(CLASS)` field. The declaration carries no
[`INCLUDE_IF`](../../reference/availability-and-targets.md) condition; the
structure is usable on every target that declares `io::file_ref` (Linux, FreeBSD, OpenBSD, macOS,
Windows, and JVM targets). Asynchronous runtime adaptation is available on Linux, FreeBSD, OpenBSD, macOS, and Windows.

An owner is either *open* (the stored reference is valid) or *closed* (the
stored reference is empty).

## Member summary

**Construction, assignment, and destruction**

| Member | Description |
| --- | --- |
| [`CONSTRUCTOR`](#constructor) | Creates a closed owner, adopts a reference, or transfers ownership. |
| [`OPERATOR:=`](#operator) | Closes the current file and transfers ownership from another owner. |
| [`DESTRUCTOR`](#destructor) | Closes the owned file. |

**Ownership**

| Member | Description |
| --- | --- |
| [`reference`](#reference) | Returns a non-owning reference to the owned file. |
| [`is_open`](#is_open) | Reports whether the owner holds a valid reference. |
| [`release`](#release) | Transfers the closing responsibility to the caller. |
| [`close`](#close) | Closes the owned file and reports the outcome. |

**Native filesystem operations**

| Member | Description |
| --- | --- |
| [`information()`](filesystem-operations.md#descriptor-operations) | The member returns an `io::file_information` snapshot of the open file. |
| [`truncate(@size U64 DEFAULT(0))`](filesystem-operations.md#descriptor-operations) | The member sets the file length in bytes and preserves the cursor. |
| [`synchronize()`](filesystem-operations.md#descriptor-operations) | The member requests synchronization of file data and metadata. |

**Transfers**

| Member | Description |
| --- | --- |
| [`read_bytes`](file-ref.md#read_bytes-and-write_bytes) | Reads into caller-provided storage with a `VOID` result, or allocates and returns a buffer. |
| [`read_bytes_partial`](file-ref.md#read_bytes-and-write_bytes) | Reads one available prefix with the same EOF and output-count contract. |
| [`write_bytes`](file-ref.md#read_bytes-and-write_bytes) | Writes the complete source range from a view or an owned buffer. |
| [`write_bytes_partial`](file-ref.md#read_bytes-and-write_bytes) | Writes one prefix of the source range and returns its size. |

## Member functions

### `CONSTRUCTOR`

```quxlang
.CONSTRUCTOR FUNCTION()                          // (1)
.CONSTRUCTOR FUNCTION(@native_ref file_ref)      // (2)
.CONSTRUCTOR FUNCTION(@OTHER TEMP& file)         // (3)
```

1. Creates a closed owner.
2. Takes exclusive ownership of `native_ref`. An empty reference produces a
   closed owner.
3. Transfers ownership from `OTHER` and leaves `OTHER` closed.

**Preconditions** (2): no other owner holds the closing responsibility for the
native file that `native_ref` designates. After construction, the caller does
not close the native file through any other copy of the reference.

### `OPERATOR:=`

```quxlang
.OPERATOR:= FUNCTION(@OTHER TEMP& file) MUT
```

Takes the reference out of `OTHER`, closes the file that this owner previously
held, and stores the incoming reference. `OTHER` is left closed. The result of
closing the previous file is discarded. Assignment of an owner to itself
preserves ownership and does not close the file.

### `DESTRUCTOR`

```quxlang
.DESTRUCTOR FUNCTION()
```

Calls [`close`](#close) and discards the result. Destroying a closed owner
performs no native call. The destructor also runs during exception unwinding,
so a file opened in a scope that exits through an exception is closed.

### `reference`

```quxlang
.reference FUNCTION() CONST: file_ref
```

**Return value**: a copy of the owned reference. The owner retains the closing
responsibility. A closed owner returns an empty reference.

The returned reference provides access to the resource for transfers. The owner retains
the obligation to close it. A non-owning reference retains its native value after closure. Calling `release()` transfers the closing obligation to the caller.

### `is_open`

```quxlang
.is_open FUNCTION() CONST: BOOL
```

**Return value**: `TRUE` when the owned reference is valid, as reported by
[`file_ref::is_valid`](file-ref.md#member-summary).

### `release`

```quxlang
.release FUNCTION() MUT: file_ref
```

Leaves this owner closed and returns the previously owned reference. The caller
becomes responsible for closing the native file.

**Return value**: the previously owned reference, or an empty reference when the
owner is closed.

### `read_bytes` and `write_bytes`

The byte-transfer members provide the [file reference byte-transfer contract](file-ref.md#read_bytes-and-write_bytes). Reads accept either a caller-provided destination or a requested allocation size. `read_bytes` fills that range or throws `io::unexpected_eof` at early EOF. Reads into caller-provided buffers return `VOID`. Supplying `@read_count WRITE& SZ` permits a short EOF result and reports the count. `read_bytes_partial` performs one transfer; a zero-byte EOF result requires the same output argument. Writes accept constant views or owned source storage. `write_bytes` completes the supplied range, while `write_bytes_partial` permits a short transfer. Writes take their size from the source range. Synchronous calls return completed values. The I/O controller intercepts calls in its coroutines and supplies asynchronous execution with the same result types.

### `close`

```quxlang
.close FUNCTION(): BOOL
```

Relinquishes ownership and then closes the native file with
[`file_ref::close`](file-ref.md#close).

**Return value**: `TRUE` for a closed owner, without a native call. Otherwise the
result of the native close.

The owner is closed after the call in every case. Copies keep their
stored native values and must be discarded when the file is closed. On
Windows, moving the owner or calling `release()` transfers the open file with
its existing completion-port association.

### Asynchronous execution

Within an I/O coroutine, `file.read_bytes(@position 0, @exact_bytes 16)` produces an `io::buffer` after completion. `GO file.read_bytes(...)` returns a future. An external caller uses the runtime's explicitly named submission functions or launches a coroutine through `ON(runtime) RUN`.

The owner must retain the open file until the operation completes. Caller-provided buffer storage must also remain valid. [File call interception](async-runtime.md#file-call-interception)

## Example

```quxlang
--8<-- "example-programs/reference-programs/file_ownership/main.qxs"
```

Output on macOS ARM64:

```text
--8<-- "example-programs/reference-programs/file_ownership/expected-output.txt"
```

## See also

- [`io::file_ref`](file-ref.md)
- [Path-based file opening](filesystem.md)
- [`io::buffer_ref` and `io::transfer_result`](buffer-ref.md)
- [Move Semantics](../../reference/move-semantics.md)
- [Constructors and Destructors](../../reference/constructors-and-destructors.md)
