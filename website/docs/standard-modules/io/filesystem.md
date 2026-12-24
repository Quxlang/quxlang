# Path-based file opening

Module `io` · source files `path.qxs`, `filesystem.qxs` and `windows_filesystem.qxs`

The opening functions return an [`io::file`](file.md) that owns the native
file or JVM resource. The selected function determines access, creation,
truncation and append behavior. On native targets, each opening function
also has an [asynchronous form](filesystem-operations.md#asynchronous-execution).
[Filesystem operations](filesystem-operations.md) describes metadata, directory
enumeration, links, changes to directory entries and whole-file transfers.

## Path types

`io::posix_path` and `io::windows_path` are distinct owning types available on
every target. Each type interprets paths using its own syntax, independently
of the host and target. `io::native_path` aliases `io::windows_path` for a
Windows compilation target and `io::posix_path` for every other target.

```quxlang
VAR source io::posix_path := "src";
VAR output io::windows_path := "C:\\build";
VAR input_name := source.join("main.qxs");
VAR output_name := output.join("main.exe");
```

The example produces `src/main.qxs` and `C:\build\main.exe` on every target.
Default construction produces an empty path. Construction from a string
constant or a `std::string` preserves the supplied bytes. Equality compares
those bytes, including letter case and separator spelling. Path operations
perform no filesystem access. Only `lexically_normal` reduces dot components.

| Operation | Result |
| --- | --- |
| `string()` | A `CONST& std::string` referring to the path's stored spelling. |
| `is_absolute()` | A `BOOL` that indicates whether the path specifies an absolute location. |
| `empty()` | The result is true when the stored string is empty. |
| `is_relative()` | The result is the negation of `is_absolute()`. |
| `root_path()` | The result contains the optional volume and the run of separators at the start of the remaining spelling. |
| `relative_path()` | The result contains the part after `root_path()`. |
| `stem()` | The result contains the final component without its last extension. |
| `extension()` | The result contains the suffix beginning at the last qualifying dot. |
| `replace_extension(suffix)` | The result replaces the extension and inserts a dot before a nonempty suffix that lacks one. An empty suffix removes the extension. |
| `lexically_normal()` | The result reduces redundant separators and dot components and selects the preferred separator. |
| `filename()` | The final component, or an empty path for a root or a trailing separator. |
| `parent_path()` | The path after removal of the final component and preceding separators up to the root. A trailing separator denotes an empty final component. |
| `join(other)` | A new path that combines the two operands according to their shared syntax. An empty operand contributes no components. |

All path-producing operations return the receiver's path type. `join` and
`replace_extension` accept that path type, a string constant or a `std::string`.
The initial dot of a filename never begins an extension. The special components
`.` and `..` have empty extensions. The extension of `file.` is `.`.

`lexically_normal()` removes trailing separators outside the root. Each `..`
cancels a preceding ordinary component when one exists. A rooted path discards
excess parent components. A relative path retains them. An empty path remains
empty. A nonempty relative sequence that cancels completely becomes `.`.
For example, `a/../b//c/` becomes `b/c` under POSIX syntax. A symbolic link can
make a normalized path refer to a different file.

A root is its own parent. The file functions accept the spelling returned by
`string()`, for example `io::open_read(@path input_name.string())`.

POSIX paths recognize only `/` as a separator. A leading `/` makes a path
absolute. Windows paths recognize both `/` and `\`. A Windows volume consists
of a drive letter followed by a colon or a UNC server and share. A rooted
drive path such as `C:\src` and a complete UNC share such as `\\server\share`
are absolute. Both `C:src` and `\src` depend on a current directory or drive.

In `join(other)`, an operand with its own volume replaces the receiver.
A leading separator without a volume retains only the receiver's volume.
Otherwise, the operation inserts the type's `preferred_separator` (`/` for
POSIX and `\` for Windows) between nonempty operands unless the receiver
ends in a separator or consists of a drive letter and colon alone.

## Function summary

| Function | Access | Absent file | Existing contents |
| --- | --- | --- | --- |
| [`open_read`](#open_read) | Reading | Failure by default | Preserved |
| [`open_read_write`](#open_read_write) | Reading and writing | Created | Preserved |
| [`open_replace`](#open_replace) | Reading and writing | Created | Discarded |
| [`open_create_new`](#open_create_new) | Reading and writing | Created | Failure |
| [`open_append`](#open_append) | Appending | Created | Preserved |
| [`create_temporary_path`](#create_temporary_path) | Not applicable | Creates a new temporary file | Not applicable |

## Directory observations

`io::directory_observation` is a rooted object that owns one local
directory watch. A default-constructed observation is inactive.

```quxlang
.begin FUNCTION(@directory CONST& std::string) MUT: BOOL
.unchanged FUNCTION() MUT: BOOL
```

`begin` replaces the previous watch. On Linux, it registers a nonblocking
inotify watch for the directory and its immediate children. The final path
component must identify a directory without following a symbolic link.
A successful registration returns `TRUE`. An unavailable watch returns
`FALSE`, including on platforms without an observation backend.

`unchanged` returns `TRUE` when the observation is active and no event is
pending. Writes, attribute changes, entry creation, removal, renaming,
watch loss, queue overflow and read errors invalidate the observation.
After invalidation, a caller starts a new watch before rebuilding cached
data. The observation covers changes reported by the local filesystem.
It cannot detect arbitrary changes through memory mappings, other hard
links or remote filesystems. A change may race the caller after the check.
Concurrent access to one observation requires external synchronization.

## Functions

### `open_read`

```quxlang
::open_read INCLUDE_IF(OS_IS_LINUX || OS_IS_MACOS || OS_IS_BSD || OS_IS_WINDOWS)
  FUNCTION(@path CONST& std::string, @allow_missing BOOL DEFAULT(FALSE)): file
::open_read INCLUDE_IF(ARCH_IS_JVM)
  FUNCTION(@path CONST& std::string): file
```

The function opens an existing file for reading. The parameter `path` is a
[`std::string`](../std/string.md) without a terminating null byte. POSIX uses
the native read-only access mode. Windows calls `CreateFileW` with
`OPEN_EXISTING`. The JVM constructs a `java.io.RandomAccessFile` with mode
`"r"`. On success the function returns an `io::file` that owns the open
resource. The initial position is the beginning of the file.

On native targets, `@allow_missing TRUE` returns a closed file if the path
is absent. The caller can test `file.is_open()` before reading. This case
corresponds to `ENOENT` on Linux, FreeBSD, OpenBSD and macOS and to `ERROR_FILE_NOT_FOUND` or
`ERROR_PATH_NOT_FOUND` on Windows. Other failures, including invalid paths
with embedded null bytes, propagate to the caller.

The failure conditions depend on the [POSIX](#posix-failure-conditions),
[JVM](#jvm-targets) or [Windows](#windows-targets) implementation.

### `open_read_write`

```quxlang
::open_read_write INCLUDE_IF(OS_IS_LINUX || OS_IS_MACOS || OS_IS_BSD || OS_IS_WINDOWS)
  FUNCTION(@path CONST& std::string): file
::open_read_write INCLUDE_IF(ARCH_IS_JVM)
  FUNCTION(@path CONST& std::string): file
```

The function opens a file for reading and writing. It creates the file when it
is absent. The returned `io::file` owns the open resource. Existing contents
remain intact and the initial position is the beginning of the file.

POSIX uses the native read-write access mode with the creation flag.
Windows calls `CreateFileW` with `OPEN_ALWAYS`. The JVM constructs a
`java.io.RandomAccessFile` with mode `"rw"`.

The failure conditions depend on the [POSIX](#posix-failure-conditions),
[JVM](#jvm-targets) or [Windows](#windows-targets) implementation.

### `open_replace`

```quxlang
::open_replace INCLUDE_IF(OS_IS_LINUX || OS_IS_MACOS || OS_IS_BSD || OS_IS_WINDOWS)
  FUNCTION(@path CONST& std::string): file
::open_replace INCLUDE_IF(ARCH_IS_JVM)
  FUNCTION(@path CONST& std::string): file
```

The function opens a file for reading and writing, creates an absent file and
discards any existing contents. The returned `io::file` owns the empty file.

POSIX uses the native read-write access mode with creation and truncation
flags. Windows calls `CreateFileW` with `CREATE_ALWAYS`. The JVM constructs a
`java.io.RandomAccessFile` with mode `"rw"` and sets the length to zero.

The failure conditions depend on the [POSIX](#posix-failure-conditions),
[JVM](#jvm-targets) or [Windows](#windows-targets) implementation.

### `open_create_new`

```quxlang
::open_create_new INCLUDE_IF(OS_IS_LINUX || OS_IS_MACOS || OS_IS_BSD || OS_IS_WINDOWS)
  FUNCTION(@path CONST& std::string): file
```

The function creates a new file for reading and writing. An existing directory
entry, including a symbolic link, causes failure. A single native open performs
the existence check and creation. POSIX uses `O_CREAT | O_EXCL`. Windows uses
`CREATE_NEW`.

### `open_append`

```quxlang
::open_append INCLUDE_IF(OS_IS_LINUX || OS_IS_MACOS || OS_IS_BSD || OS_IS_WINDOWS)
  FUNCTION(@path CONST& std::string): file
```

The function opens a write-only file and creates an absent file. Each native
write appends to the file. Multiple native writes in one complete transfer can
interleave with other writers. POSIX uses `O_APPEND`. Windows requests
`FILE_APPEND_DATA` and `SYNCHRONIZE`. The append handle is intended for cursor
writes. Native append semantics can override an explicit write position.

### `create_temporary_path`

```quxlang
::create_temporary_path INCLUDE_IF(OS_IS_LINUX || OS_IS_MACOS || OS_IS_BSD || OS_IS_WINDOWS)
  FUNCTION(@directory CONST& std::string DEFAULT(".")): std::string
::create_temporary_path INCLUDE_IF(ARCH_IS_JVM)
  FUNCTION(): std::string
```

On native targets the function creates and closes a new empty file in
`directory`. The default directory is the process working directory. The name
contains 128 random bits from the target operating system. Exclusive creation
fails on a name collision. POSIX creation requests mode `0600`, subject to the
process creation mask. The caller is responsible for removing the directory entry.
[`create_temporary_directory`](filesystem-operations.md#directories) creates an
independent directory.

On JVM targets the function calls `java.io.File.createTempFile` with the
prefix `quxlang-cortado-` and the suffix `.tmp`. It registers the file for
deletion when the virtual machine exits. Both forms return the new path.

## POSIX failure conditions

On Linux, FreeBSD, OpenBSD and macOS, each function copies `path` into a null-terminated byte
sequence, calls the native `open` function, and transfers the returned
descriptor to the result. The following rules apply to all five functions.

- A `path` that contains a byte equal to zero throws the `I32` value `-1`
  before any native call.
- Except for the missing path case of `open_read(@allow_missing TRUE, ...)`,
  a failed native `open` call throws its negative `I32` result. On Linux the value is the negated error number of the system call. On
  FreeBSD, OpenBSD and macOS the value is `-1`.

No file remains open when a function throws.

Each new descriptor has the close-on-exec flag. The operating system closes
the descriptor when the process executes another program image.

The creation mode of `open_read_write`, `open_replace`, `open_create_new` and
`open_append` is `0666`, subject to the process creation mask.

## Windows targets

The Windows-only function `io::terminated_utf16(@ARG:value CONST& std::string): std::dynarr#U16` encodes a UTF-8 string for native interfaces. The returned array includes one terminating zero. Invalid UTF-8 and embedded zero bytes throw `io::invalid_unicode`. The function takes linear time and space in the input size.

The functions decode a UTF-8 path, convert it to a null-terminated UTF-16
sequence and open a synchronous handle. The handle permits shared read, write
and delete access. `open_read` requests read access. `open_read_write` and
`open_replace` request read and write access, as does `open_create_new`.
`open_append` requests append and synchronization rights. An embedded zero
byte throws the `I32` value `-1`. Invalid UTF-8 throws `io::invalid_unicode`.
Except for the missing path case of `open_read(@allow_missing TRUE, ...)`, a
failed `CreateFileW` call throws the native error number as an `I32`.

## JVM targets

On targets for which `ARCH_IS_JVM` holds, the functions convert `path` to a Java
string and construct a `java.io.RandomAccessFile`. Java I/O exceptions
propagate directly out of the generated JVM program. The returned owner
holds the JVM form of [`io::file_ref`](file-ref.md#jvm-targets).

## Target restrictions

| Target | `open_read`, `open_read_write`, `open_replace` | `open_create_new` and `open_append` | `create_temporary_path` |
| --- | --- | --- | --- |
| Linux, FreeBSD, OpenBSD and macOS | Native `open` | Native `open` | Native exclusive creation |
| Windows | `CreateFileW` | `CreateFileW` | Native exclusive creation |
| JVM | `java.io.RandomAccessFile` | Unavailable | `java.io.File.createTempFile` |

A Windows program that needs an overlapped handle can import a newly opened native handle into an `io_descriptor_ref`,
construct a `file_ref` from that descriptor, and transfer the closing
obligation to an `io::file`. The native handle keeps its completion-port association until closure. [Windows descriptor imports](io-descriptor-ref.md#constructor)

## Example

The program opens `/dev/null` with two access modes and shows both failure
forms. `/dev/null` accepts every write and reports end of file for every read,
so the program leaves no file behind.

```quxlang
--8<-- "example-programs/reference-programs/open_files/main.qxs"
```

Output on macOS ARM64:

```text
--8<-- "example-programs/reference-programs/open_files/expected-output.txt"
```

## See also

- [`io::file`](file.md)
- [`io::file_ref`](file-ref.md)
- [`std::string`](../std/string.md)
- [Exceptions](../../reference/exceptions.md)
