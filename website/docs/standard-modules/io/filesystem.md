# Path-based file opening

Module `io` · source files `path.qxs`, `filesystem.qxs` and `windows_filesystem.qxs`

The functions `io::open_read`, `io::open_read_write`, and `io::open_replace`
open a file that a path names and return an [`io::file`](file.md) that owns the
resulting native file. The functions differ in the access mode and in the
treatment of an absent or existing file. `io::create_temporary_path` creates an
empty temporary file on JVM targets and returns its path.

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
preserve `.` and `..` components and perform no filesystem access.

| Operation | Result |
| --- | --- |
| `string()` | A `CONST& std::string` referring to the path's stored spelling. |
| `is_absolute()` | A `BOOL` that indicates whether the path specifies an absolute location. |
| `filename()` | The final component, or an empty path for a root or a trailing separator. |
| `parent_path()` | The path after removal of the final component and preceding separators up to the root. A trailing separator denotes an empty final component. |
| `join(other)` | A new path that combines the two operands according to their shared syntax. An empty operand contributes no components. |

`filename()`, `parent_path()` and `join(other)` return the receiver's path type.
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
::open_read INCLUDE_IF(OS_IS_LINUX || OS_IS_MACOS || OS_IS_BSD)
  FUNCTION(@path CONST& std::string, @allow_missing BOOL DEFAULT(FALSE)): file    // (1)
::open_read INCLUDE_IF(ARCH_IS_JVM)
  FUNCTION(@path CONST& std::string): file    // (2)
::open_read INCLUDE_IF(OS_IS_WINDOWS)
  FUNCTION(@path CONST& std::string, @allow_missing BOOL DEFAULT(FALSE)): file    // (3)
```

Opens an existing file for reading.

1. Opens `path` with the native read-only access mode.
2. Constructs a `java.io.RandomAccessFile` with mode `"r"`.
3. Calls `CreateFileW` with `OPEN_EXISTING`.

**Parameters**: `path` is the path of the file, as a
[`std::string`](../std/string.md) without a terminating null byte.

**Return value**: an open `io::file` that owns the new native file. The initial
file position is the beginning of the file.

On native targets, `@allow_missing TRUE` returns a closed file if the path
is absent. The caller can test `file.is_open()` before reading. This case
corresponds to `ENOENT` on Linux, FreeBSD, OpenBSD and macOS and to `ERROR_FILE_NOT_FOUND` or
`ERROR_PATH_NOT_FOUND` on Windows. Other failures, including invalid paths
with embedded null bytes, propagate to the caller.

The failure conditions depend on the [POSIX](#posix-failure-conditions),
[JVM](#jvm-targets) or [Windows](#windows-targets) implementation.

### `open_read_write`

```quxlang
::open_read_write INCLUDE_IF(OS_IS_LINUX || OS_IS_MACOS || OS_IS_BSD)
  FUNCTION(@path CONST& std::string): file    // (1)
::open_read_write INCLUDE_IF(ARCH_IS_JVM)
  FUNCTION(@path CONST& std::string): file    // (2)
::open_read_write INCLUDE_IF(OS_IS_WINDOWS)
  FUNCTION(@path CONST& std::string): file    // (3)
```

Opens a file for reading and writing and creates the file when it is absent.
Existing contents are preserved, and the initial file position is the beginning
of the file.

1. Opens `path` with the native read-write access mode and the creation flag.
2. Constructs a `java.io.RandomAccessFile` with mode `"rw"`.
3. Calls `CreateFileW` with `OPEN_ALWAYS`.

**Return value**: an open `io::file` that owns the new native file.

The failure conditions depend on the [POSIX](#posix-failure-conditions),
[JVM](#jvm-targets) or [Windows](#windows-targets) implementation.

### `open_replace`

```quxlang
::open_replace INCLUDE_IF(OS_IS_LINUX || OS_IS_MACOS || OS_IS_BSD)
  FUNCTION(@path CONST& std::string): file    // (1)
::open_replace INCLUDE_IF(ARCH_IS_JVM)
  FUNCTION(@path CONST& std::string): file    // (2)
::open_replace INCLUDE_IF(OS_IS_WINDOWS)
  FUNCTION(@path CONST& std::string): file    // (3)
```

Opens a file for reading and writing, creates the file when it is absent, and
discards existing contents.

1. Opens `path` with the native read-write access mode, the creation flag, and
   the truncation flag.
2. Constructs a `java.io.RandomAccessFile` with mode `"rw"` and sets the file
   length to zero.
3. Calls `CreateFileW` with `CREATE_ALWAYS`.

**Return value**: an open `io::file` that owns the new, empty native file.

The failure conditions depend on the [POSIX](#posix-failure-conditions),
[JVM](#jvm-targets) or [Windows](#windows-targets) implementation.

### `create_temporary_path`

```quxlang
::create_temporary_path INCLUDE_IF(ARCH_IS_JVM)
  FUNCTION(): std::string
```

Creates an empty temporary file through `java.io.File.createTempFile` with the
name prefix `quxlang-cortado-` and the name suffix `.tmp`, registers the file
for deletion when the Java virtual machine exits, and returns the path of the
file.

**Return value**: the path of the new temporary file.

**Target restrictions**: the function is declared only when `ARCH_IS_JVM` holds.

## POSIX failure conditions

On Linux, FreeBSD, OpenBSD and macOS, each function copies `path` into a null-terminated byte
sequence, calls the native `open` function, and transfers the returned
descriptor to the result. The following conditions apply to all three
functions.

**Exceptions**:

- A `path` that contains a byte equal to zero throws the `I32` value `-1`
  before any native call.
- A failed native `open` call throws the negative `I32` value that the call
  returns. On Linux the value is the negated error number of the system call. On
  FreeBSD, OpenBSD and macOS the value is `-1`.

No file remains open when a function throws.

**Descriptor properties**: every descriptor is opened with the close-on-exec
flag, so a program image started by the process does not inherit the descriptor.

**Creation permissions**: a file that `open_read_write` or `open_replace`
creates receives read and write permission for the owner, the group, and other
users, reduced by the file mode creation mask of the process.

## Windows targets

The functions decode a UTF-8 path, convert it to a null-terminated UTF-16
sequence and open a synchronous handle. The handle permits shared read, write
and delete access. `open_read` requests read access. `open_read_write` and
`open_replace` request read and write access. Embedded zero bytes throw the
`I32` value `-1`. Invalid UTF-8 throws `io::invalid_unicode`. A failed
`CreateFileW` call throws the native error number represented as an `I32`.

## JVM targets

On targets for which `ARCH_IS_JVM` holds, the functions convert `path` to a Java
string and construct a `java.io.RandomAccessFile`. Java I/O exceptions are not
translated; they propagate out of the generated JVM program. The returned owner
holds the JVM form of [`io::file_ref`](file-ref.md#jvm-targets).

## Target restrictions

| Target | `open_read`, `open_read_write`, `open_replace` | `create_temporary_path` |
| --- | --- | --- |
| Linux, FreeBSD, OpenBSD and macOS | Native `open` | Not declared |
| JVM | Declared; `java.io.RandomAccessFile` | Declared |
| Windows | Declared through `CreateFileW` | Not declared |

A Windows program that needs an overlapped handle can import a newly opened native handle into an `io_descriptor_ref`,
construct a `file_ref` from that descriptor, and transfer the closing
obligation to an `io::file`. The native handle keeps its completion-port association until closure. [Windows descriptor imports](io-descriptor-ref.md#constructor)

The module declares no function that removes, renames, or queries a file.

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
