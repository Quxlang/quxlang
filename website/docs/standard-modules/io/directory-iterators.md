# Directory iterators

Module `io` · source files `directory_iterators.qxs` and `directories.qxs`

`io::directory_iterator` visits the immediate children of one directory.
`io::recursive_directory_iterator` visits an entire tree in depth-first order.
Both types support ordinary calls and coroutines on
[`io::async_runtime`](async-runtime.md) on Linux, macOS, FreeBSD, OpenBSD and Windows.

## Example

The first loop counts the two directories immediately below the temporary
root. The coroutine uses the `ITER` binding to inspect the depth and suppress
descent into `cache`. The count therefore includes only `source/main.qxs`.

```quxlang
--8<-- "example-programs/reference-programs/directory_iterators/main.qxs"
```

The program produces the following output.

```text
--8<-- "example-programs/reference-programs/directory_iterators/expected-output.txt"
```

## Common interface

The following declarations use `iterator` for the enclosing iterator type.
The two types are distinct. Their positions and end values cannot be mixed.

```quxlang
.CONSTRUCTOR FUNCTION()
.CONSTRUCTOR FUNCTION(@path std::string)
.BEGIN FUNCTION() CONST: iterator
.END FUNCTION() CONST: iterator
.at_end FUNCTION() CONST: BOOL
.OPERATOR== FUNCTION(@OTHER CONST& iterator) CONST: BOOL
.OPERATOR-> FUNCTION() CONST: CONST& directory_entry
.directory FUNCTION() CONST: CONST& native_path
.path FUNCTION() CONST: native_path
.OPERATOR++ FUNCTION() AUTOASYNC MUT: BOOL
.advance FUNCTION() MUT: BOOL
.close FUNCTION() MUT
```

Default construction produces an end iterator. Construction with `@path`
opens the directory and selects its first entry. An empty directory produces
an end iterator. The path follows the [native spelling rules](filesystem-operations.md).
The constructor retains the spelling by value. Both iterators omit `.` and `..`
and preserve the native enumeration order within each directory. The order
is unspecified and can change between traversals.

`BEGIN()` returns a copy at the current position. `END()` returns an end
iterator. Two iterators compare equal if they share a traversal or both are
at the end. Separate constructions with the same path create independent
traversals. `at_end()` reports whether a position is at the end.

The [iterator loop](../../reference/loop-statements.md#iterator-loops)
accepts either type as a range through `IN` or as an iterator through `START`
and `END`. A named iterator also supports single-pass algorithms such as
`std::find_if`. Every copy shares the current position. Advancing a copy
advances the original. A second traversal requires a new construction.

`cursor->` and the `ITEM` binding designate the current
[`io::directory_entry`](filesystem-operations.md#directories). Its `name`
contains one filename. Its `type` describes the entry itself and can be
`io::file_type::unknown`. The iterator does not query metadata for every
entry. `directory()` references the containing path. `path()` creates an
owning path equivalent to `cursor.directory().join(cursor->.name)`.
A relative input produces a relative result.

`cursor++` and `cursor.advance()` select the next entry and return `TRUE`
if it exists. Both return `FALSE` at the end. The following loop retains
each current entry only for the body of its iteration.

```quxlang
VAR cursor io::directory_iterator :(@path directory.string());
LOOP WHILE (cursor.at_end() == FALSE) DO {
  VAR entry CONST& io::directory_entry := cursor->;
  process(@entry entry);
  cursor++;
}
```

Dereferencing a position and inspecting its paths require a current entry.
The references expire on advancement or closure through any copy, or on
destruction of the last owner. A value such as `VAR saved io::directory_entry := cursor->;`
retains an independent name and type.

`close()` releases the native streams and ends the traversal for every copy.
Repeated closure has no effect. Exhaustion and destruction of the final owner
also release the streams. A `BREAK` from a loop over a temporary releases the
temporary at loop exit. A named iterator outside the loop retains the current
position until advancement, closure or destruction.

## Recursive traversal

```quxlang
.depth FUNCTION() CONST: SZ
.recursion_pending FUNCTION() CONST: BOOL
.disable_recursion_pending FUNCTION() MUT
.pop FUNCTION() MUT: BOOL
```

The root itself is excluded. Its immediate children have depth zero.
Each directory precedes its children. The next increment enters the current
directory, visits its children and eventually resumes at its next sibling.
An empty directory still has an entry. An exhausted directory releases its
stream before traversal resumes in its parent.

`depth()` returns the current nesting depth. `recursion_pending()` is true
when the next increment can enter the current entry. The native directory
record can report an unknown type. In that case the increment first checks
the entry's type without following its final symbolic link.
`disable_recursion_pending()` suppresses both the check and descent for this
position. These three members require a current entry.

`pop()` abandons the remaining entries of the containing directory and selects
the next position in the parent traversal. It returns `TRUE` if it selects an
entry. At depth zero it ends the traversal. At the end it returns `FALSE`.
Since `pop()` already changes the position, an additional increment would
skip the newly selected entry. `disable_recursion_pending()` leaves advancement
to the loop.

The initial path follows ordinary platform path resolution. During traversal,
symbolic links and Windows reparse points are leaves. Linux opens a child
relative to the open parent descriptor with `O_NOFOLLOW`. A parent rename
does not redirect that lookup. Returned paths continue to use the original
root spelling. Other native targets resolve the child path at descent.
Enumeration provides no snapshot. Concurrent changes can add, omit, replace
or remove entries between a read and a subsequent operation.

## Coroutines and futures

The `@path` constructor, `advance()`, `++`, `pop()` and `close()` support
coroutine execution under [`io::async_controller`](async-controller.md).
An ordinary iterator loop on the I/O runtime uses the same syntax and result
types as a synchronous loop. A buffered increment completes on the caller.
A native read, a descent requiring I/O or a stream closure can suspend the
coroutine while a file worker executes the operation. Automatic destruction
releases any remaining streams synchronously.

The runtime also provides explicit submissions.

| Submission | Result |
| --- | --- |
| `runtime.submit_directory_iterator(@path name)` | `std::future#io::directory_iterator` |
| `runtime.submit_recursive_directory_iterator(@path name)` | `std::future#io::recursive_directory_iterator` |
| `runtime.submit_advance(@iterator cursor)` | `std::future#BOOL` |

The opening submissions own the path. `submit_advance` retains the shared
traversal until completion, including when the caller discards the future.
Its result has the semantics of `advance()`. The future can already be ready
when the method returns. The following operations process the first position
and start an increment.

```quxlang
VAR opening := runtime.submit_recursive_directory_iterator(@path directory.string());
VAR cursor := opening.get();
IF (cursor.at_end() == FALSE) {
  VAR first := cursor.path();
  VAR next := runtime.submit_advance(@iterator cursor);
  process_path(@path first);
  VAR has_next := next.get();
}
```

`ON(runtime) RUN cursor.advance()` and `GO cursor.advance()` launch the
coroutine member with a reference to the receiver. The receiver must remain
alive at a stable address until that call finishes. No access through another
copy or a previously obtained reference may overlap an operation that changes
the shared position. The consumer observes completion by awaiting the result,
retrieving the future or draining the runtime.

## Storage and failure conditions

The flat iterator retains one native stream, one buffer and the current entry.
The recursive iterator maintains one stream and bounded buffer per active
directory. It uses an explicit stack and one mutable path. Storage depends on
the depth and the path and filename lengths. It is independent of the total
entry count. Repeated increments reuse the filename storage. Linux reads
16 KiB blocks with `getdents64`. A file worker on macOS, FreeBSD, OpenBSD or
Windows can read ahead by up to 32 entries. A read-ahead error is delivered
after the preceding buffered entries. [`read_directory`](filesystem-operations.md#directories)
collects all immediate children into an owning array.

A native open, read or metadata failure throws `io::filesystem_failure`.
An invalid spelling follows the [filesystem failure rules](filesystem-operations.md#failure-conditions).
A failed open produces no iterator. A failed traversal step releases the
streams, leaves all copies at the end and propagates the exception. A
submission failure before traversal starts leaves the position unchanged.
Cleanup discards native close errors. A future delivers a stored exception
through `get()`.
