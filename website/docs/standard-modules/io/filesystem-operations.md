# Filesystem operations

Module `io` · source files `file_information.qxs`, `directories.qxs`,
`filesystem_changes.qxs`, `whole_files.qxs` and `filesystem_operations.qxs`

The native filesystem interface is available on Linux, macOS, FreeBSD, OpenBSD
and Windows. Each operation has a synchronous form and a form for
[`io::async_runtime`](async-runtime.md). The signatures below omit the common
`INCLUDE_IF` condition. The [path and opening reference](filesystem.md)
specifies lexical operations, file creation modes and JVM availability.

The path parameters accept `std::string` values. A [`native_path`](filesystem.md#path-types)
exposes its stored spelling through `string()`. POSIX paths contain native bytes.
Windows paths contain UTF-8 and convert to UTF-16 for native calls. A relative
path resolves against the process working directory when the native operation
executes. Submitting an asynchronous operation captures the spelling.

## Example

The coroutine publishes a file, reads its metadata and removes the directory
entry. The main function uses explicit submissions for the containing directory.
The call to `result.get()` establishes the order between removal and enumeration.

```quxlang
--8<-- "example-programs/reference-programs/filesystem_runtime/main.qxs"
```

The program produces the following output.

```text
--8<-- "example-programs/reference-programs/filesystem_runtime/expected-output.txt"
```

## Metadata

```quxlang
::information FUNCTION(@path CONST& std::string, @allow_missing BOOL DEFAULT(FALSE)): file_information
::link_information FUNCTION(@path CONST& std::string, @allow_missing BOOL DEFAULT(FALSE)): file_information
::exists FUNCTION(@path CONST& std::string): BOOL
::is_regular_file FUNCTION(@path CONST& std::string): BOOL
::is_directory FUNCTION(@path CONST& std::string): BOOL
::is_symbolic_link FUNCTION(@path CONST& std::string): BOOL
```

`information` follows the final symbolic link. `link_information` describes the
final directory entry itself. Native path resolution still applies to intermediate
components and trailing separators. On Windows the latter operation opens the
reparse point. A symbolic link has type `symbolic_link`. Other reparse tags
have type `other`.

By default a failed lookup throws [`filesystem_failure`](#failure-conditions).
With `@allow_missing TRUE` an absent path or a non-directory intermediate
component produces `file_type::missing`. POSIX identifies these conditions by
`ENOENT` and `ENOTDIR`. Windows uses `ERROR_FILE_NOT_FOUND`,
`ERROR_PATH_NOT_FOUND` and `ERROR_DIRECTORY`. Access failures still propagate.

The four predicates apply the corresponding `file_information` member to a
lookup with `@allow_missing TRUE`. Only `is_symbolic_link` uses
`link_information`. For a dangling link, `exists` returns false and
`is_symbolic_link` returns true. A lookup describes a point in time. A subsequent
operation on the path can observe another file.

### `io::file_information`

| Member | Type | Meaning |
| --- | --- | --- |
| `type` | `io::file_type` | The field identifies the object or a missing path. |
| `size` | `U64` | The field records the logical size in bytes. The meaning for directories and special files is platform-dependent. |
| `link_count` | `U64` | The field records the native hard link count. |
| `last_write_seconds` | `I64` | The field records the modification time in whole POSIX seconds since 1970-01-01 UTC. |
| `permissions` | `io::file_permissions` | The field contains the low twelve mode bits on POSIX targets. Windows omits the field. |

The `file_type` values are `missing`, `unknown`, `regular_file`, `directory`,
`symbolic_link`, `named_pipe`, `socket`, `character_device`, `block_device` and
`other`. A default-constructed record has type `missing`. A missing result has
zero numeric fields. The members `exists()`, `is_regular_file()`, `is_directory()`
and `is_symbolic_link()` return `BOOL` without performing further I/O.
`exists()` is false only for `missing`.

Linux metadata queries use `statx`. A kernel without this operation reports its
native error. macOS and the BSD targets use `stat`, `lstat` and `fstat`.
Windows queries a handle with shared read, write and delete access. For a pipe
or character device on Windows only the type is populated.

### Descriptor operations

```quxlang
.information FUNCTION() CONST: file_information
.truncate FUNCTION(@size U64 DEFAULT(0)) CONST
.synchronize FUNCTION() CONST
```

Both [`file`](file.md) and [`file_ref`](file-ref.md) provide these members.
`information()` queries the open object and remains independent of subsequent
renames. `truncate()` sets the file length to zero. With `@size`, the member
sets the length in bytes, discarding any data beyond the new end. The handle
must allow size changes. The native filesystem can restrict extension.
A size greater than 2⁶³ − 1 throws `filesystem_failure` with `EINVAL` on POSIX
or `ERROR_INVALID_PARAMETER` on Windows before a native request is issued.

`synchronize()` calls the native file synchronization operation
(`fsync` or `FlushFileBuffers`). The handle must support synchronization.
The three operations preserve the cursor, even when truncation leaves it
beyond the new end. Synchronization of a file does not synchronize the
containing directory.

## Directories

```quxlang
::current_directory FUNCTION(): native_path
::read_directory FUNCTION(@path CONST& std::string): directory_entries
::create_directory FUNCTION(@path CONST& std::string)
::create_directories FUNCTION(@path CONST& std::string)
::create_temporary_directory FUNCTION(@directory CONST& std::string DEFAULT(".")): native_path
::remove_directory FUNCTION(@path CONST& std::string, @allow_missing BOOL DEFAULT(FALSE))
```

`current_directory` returns the process working directory. `read_directory`
collects one level of entries in native enumeration order. It excludes `.`
and `..` and closes the native directory stream before returning. Concurrent
changes may affect the set of returned entries. The result type
`directory_entries` aliases `std::dynarr#io::directory_entry`.

Each `directory_entry` owns a `name` of type `native_path` containing a single
filename and a `type` of type `file_type`. The type describes the entry itself
when the directory reports it. An unreported type is `unknown`. A separate
`link_information` call on `directory.join(entry.name).string()` supplies
metadata when necessary. Storage grows with the number and size of the names.

[`io::directory_iterator` and `io::recursive_directory_iterator`](directory-iterators.md)
provide single-pass iteration over one directory or a tree. Both support
`LOOP ITEM` and the asynchronous runtime. They retain a bounded buffer for
each active directory and reuse the current entry's filename storage.

`create_directory` creates one directory. The parent must exist and the final
name must be unused. `create_directories` creates missing parents and succeeds
when the requested path already identifies a directory. It follows existing
directory links and preserves native resolution of dot components. A failure
can leave newly created parent directories in place. The initial POSIX mode is
`0777` subject to the process creation mask.

`create_temporary_directory` creates a directory with a randomly generated name
under `directory`. It requests POSIX mode `0700` subject to the process creation
mask. A name collision fails. The caller owns the resulting directory entry.
[`create_temporary_path`](filesystem.md#create_temporary_path) creates a closed
empty file instead.

`remove_directory` requires an empty directory. It performs no recursive
deletion. With `@allow_missing TRUE` the operation accepts a missing entry.

## Files and links

```quxlang
::remove_file FUNCTION(@path CONST& std::string, @allow_missing BOOL DEFAULT(FALSE))
::rename FUNCTION(@source CONST& std::string, @destination CONST& std::string)
::create_hard_link FUNCTION(@source CONST& std::string, @destination CONST& std::string)
```

`remove_file` removes a directory entry for a file. Removing a symbolic link
leaves its target intact. Windows requires `remove_directory` for directory
links. With `@allow_missing TRUE` both removal functions suppress `ENOENT`
on POSIX or `ERROR_FILE_NOT_FOUND` and `ERROR_PATH_NOT_FOUND` on Windows.
Other failures propagate.

`rename` performs a native rename with replacement enabled. On Windows,
the operation requests POSIX rename semantics so that open handles can
continue to access a replaced file. Native rules govern directory
replacement and sharing conflicts. A move
across filesystems can fail. The operation never falls back to copying.
`create_hard_link` creates a new name for the source on the same filesystem.
The destination must be absent and the filesystem must support hard links.

### POSIX links and permissions

The following declarations are available on Linux, macOS, FreeBSD and OpenBSD.

```quxlang
::create_symbolic_link FUNCTION(@target CONST& std::string, @path CONST& std::string)
::read_symbolic_link FUNCTION(@path CONST& std::string): native_path
::set_permissions FUNCTION(@path CONST& std::string, @permissions file_permissions)
```

`create_symbolic_link` stores `target` at the new entry `path`. The target may
be absent. A relative target resolves from the link's containing directory.
`read_symbolic_link` returns the stored spelling without resolution.
`set_permissions` follows the final link and requests replacement of the
permission bits. Ownership, privileges and native filesystem rules can restrict
the result.

`file_permissions` is a 32-bit flag set. It contains `read_user`, `write_user`,
`execute_user`, the corresponding `_group` and `_other` flags, `sticky`,
`set_group_id` and `set_user_id`. The flags use their POSIX mode bit values.

## Whole-file transfers

```quxlang
::read_file FUNCTION(@path CONST& std::string, @max_bytes SZ DEFAULT((0 AS SZ) #!!)): buffer
::write_file FUNCTION(@path CONST& std::string, @buffer_ref buffer_const_ref): SZ
::append_file FUNCTION(@path CONST& std::string, @buffer_ref buffer_const_ref): SZ
::write_file_atomic FUNCTION(@path CONST& std::string, @buffer_ref buffer_const_ref): SZ
::copy_file FUNCTION(@source CONST& std::string, @destination CONST& std::string): U64
```

Each writing function also accepts `@buffer io::buffer` in place of
`@buffer_ref`. The two source parameters are mutually exclusive. The functions
return the number of bytes written after checking the final native close.

| Function | Behavior |
| --- | --- |
| `read_file` | The result owns bytes read up to EOF or `max_bytes`. A limit of zero still opens the path. The function requires no prior size query. |
| `write_file` | The function creates or truncates the file and writes the entire source. A failure can leave a prefix in place. |
| `append_file` | The function creates an absent file and uses native append mode. Concurrent writers can interleave between native writes. |
| `write_file_atomic` | The function writes and closes an exclusively created sibling and renames that sibling over the destination. Failure before replacement triggers best-effort cleanup of the sibling. |
| `copy_file` | The function copies the contents in blocks of at most 65,536 bytes. It requires a new destination. A failed transfer can leave a partially written file. |

A successful atomic replacement installs a new file. Existing hard links and
open handles continue to identify the old object where the platform permits
replacement. The new file receives the creation permissions of a temporary file.
The operation does not preserve the previous metadata or guarantee durability
after a crash. The containing directory must permit creation and rename.
`copy_file` copies only file contents.

## Asynchronous execution

A direct call in a coroutine controlled by `io::async_controller` suspends
until completion and returns the synchronous result type. `ON(runtime) RUN`
launches a coroutine from an ordinary function. `GO` starts a concurrent call
inside a coroutine. The corresponding overloads accept path strings by value.
The controller keeps the path storage alive across suspension. The same
rules apply to the five [opening functions](filesystem.md#function-summary).

The [runtime](async-runtime.md) also provides the following explicit
submissions. Each member takes the named arguments of the corresponding
function and returns `std::future#T`. The table gives `T`. A path can be
changed or destroyed after the submission returns. A `@buffer_ref` source
must remain readable and unchanged through completion. An owned `@buffer`
moves into the operation when passed with `MOVE`. A descriptor and its native
resource must remain valid through completion.

| Runtime member | Future value type |
| --- | --- |
| `submit_open_read`, `submit_open_read_write`, `submit_open_replace`, `submit_open_create_new`, `submit_open_append` | `io::file` |
| `submit_information(@path, ...)`, `submit_link_information(@path, ...)`, `submit_information(@descriptor)` | `io::file_information` |
| `submit_exists`, `submit_is_regular_file`, `submit_is_directory`, `submit_is_symbolic_link` | `BOOL` |
| `submit_truncate(@descriptor, @size U64 DEFAULT(0))` | `VOID` |
| `submit_synchronize(@descriptor)` | `VOID` |
| `submit_close(@file)` | `BOOL` |
| `submit_current_directory`, `submit_create_temporary_directory`, `submit_read_symbolic_link` | `io::native_path` |
| `submit_read_directory` | `io::directory_entries` |
| [`submit_directory_iterator`](directory-iterators.md#coroutines-and-futures) | `io::directory_iterator` |
| [`submit_recursive_directory_iterator`](directory-iterators.md#coroutines-and-futures) | `io::recursive_directory_iterator` |
| [`submit_advance(@iterator)`](directory-iterators.md#coroutines-and-futures) | `BOOL` |
| `submit_create_temporary_path` | `std::string` |
| `submit_create_directory`, `submit_create_directories`, `submit_remove_directory`, `submit_remove_file` | `VOID` |
| `submit_rename`, `submit_create_hard_link`, `submit_create_symbolic_link`, `submit_set_permissions` | `VOID` |
| `submit_read_file` | `io::buffer` |
| `submit_write_file`, `submit_append_file`, `submit_write_file_atomic` | `SZ` |
| `submit_copy_file` | `U64` |

The POSIX restrictions also apply to the submission members. The four
path predicates can also be launched directly with `ON(runtime) RUN`.
`runtime.submit_close(@file MOVE(owner))` transfers the file into a worker job
and leaves `owner` closed. All other uses of the file must finish before this
submission. The future reports the native close result. An ordinary `file.close()`
call and automatic file destruction retain their synchronous behavior.

Independent submissions have no completion ordering guarantee. A caller establishes
dependencies by awaiting a result or retrieving its future before submitting
the dependent operation.

On Linux with io_uring, opens, metadata queries, truncation, synchronization and
single directory-entry changes use kernel requests. An unsupported opcode
can fall back to a worker. Other native backends perform these operations in
the file worker pool. `read_directory`, recursive creation, whole-file transfers,
temporary creation, explicit close submissions, permission changes and link
reads execute as complete worker jobs on every backend. An iterator increment
consumes a buffered entry directly or submits one worker job. The scheduler can run
other coroutines while a file worker blocks. [Scheduling and shutdown](async-runtime.md#scheduling-and-shutdown)
specifies capacity and draining.

## Failure conditions

An embedded zero byte in a path throws `I32(-1)`. Invalid Windows UTF-8
or an unrepresentable UTF-16 name throws `io::invalid_unicode`. An open failure
uses the [opening function's error representation](filesystem.md#posix-failure-conditions).
Native directory, metadata, link, truncation, synchronization and checked close failures
throw `io::filesystem_failure`. Its `code` member is a `U32` containing the
positive POSIX error number or the Windows system error number. Byte transfer
failures use the [file transfer exceptions](file-ref.md#read_bytes-and-write_bytes).

Allocation, argument conversion and path preparation may throw before a
submission returns. A started operation delivers its result or exception
through the await expression or the future's `get()`. An operation continues
to own its storage until native completion, including when the caller discards
the future. The runtime includes these operations in `drain()`.
