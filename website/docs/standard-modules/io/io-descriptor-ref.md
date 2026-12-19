# `io::io_descriptor_ref`

Module `io` · source files `io_descriptor_ref.qxs` and `windows_completion_bindings.qxs`

`io::io_descriptor_ref` references one native resource. Copies identify the
same open file or socket. A reference can outlive the resource, and destroying
the last reference does not close it. [File references](file-ref.md) ·
[File owners](file.md)

## Declaration

```quxlang
::io_descriptor_ref INCLUDE_IF(OS_IS_LINUX || OS_IS_MACOS || OS_IS_BSD) STRUCT
::io_descriptor_ref INCLUDE_IF(OS_IS_WINDOWS) STRUCT
```

On Linux, FreeBSD, OpenBSD and macOS, the reference contains an `I32` file descriptor.
On Windows, the reference contains an `ADDRESS`. Copies reference the same handle.

## Member summary

| Member | Description |
| --- | --- |
| [`CONSTRUCTOR`](#constructor) | Creates an invalid reference or stores a native descriptor or handle. |
| [`native_handle`](#native_handle) | Returns the stored native value. |
| [`is_valid`](#is_valid) | Reports whether the stored value can identify an open resource. |

## Member functions

### `CONSTRUCTOR`

Linux, FreeBSD, OpenBSD and macOS use the following constructors.

```quxlang
.CONSTRUCTOR FUNCTION()                          // (1)
.CONSTRUCTOR FUNCTION(@native_handle I32)        // (2)
```

Windows:

```quxlang
.CONSTRUCTOR FUNCTION()                          // (1)
.CONSTRUCTOR FUNCTION(@native_handle ADDRESS)    // (2)
```

1. Creates an invalid reference. The POSIX structure stores `-1`. The Windows structure stores a null handle.
2. Stores `native_handle` without acquiring ownership and without validating
   the value against the operating system.

On Windows, the kernel associates each open overlapped handle with one port and completion key until closure. All submissions through any alias must use the same port and key. The caller keeps the handle open through completion.

### `native_handle`

```quxlang
.native_handle FUNCTION() CONST: I32        // Linux, FreeBSD, OpenBSD and macOS
.native_handle FUNCTION() CONST: ADDRESS    // Windows
```

**Return value**: the stored descriptor or handle, in the form that native
system interfaces accept.

### `is_valid`

```quxlang
.is_valid FUNCTION() CONST: BOOL
```

On Linux, FreeBSD, OpenBSD and macOS, the function returns `TRUE` when the
stored descriptor is nonnegative. On Windows, the function returns `TRUE`
when the stored handle is neither the null
address nor `INVALID_HANDLE_VALUE` (the address one below the null address).

Closing the native resource leaves its stored value in copies. The caller retires those copies before the operating system can reuse the value.

## Target restrictions

| Target | Native value type | Invalid values |
| --- | --- | --- |
| Linux, FreeBSD, OpenBSD and macOS | `I32` | Every negative value. The default value is `-1`. |
| Windows | `ADDRESS` | The null address and `INVALID_HANDLE_VALUE`. The default value is the null address. |

The type is not declared on other targets, including JVM targets.

## Example

```quxlang
--8<-- "example-programs/reference-programs/descriptor_reference/main.qxs"
```

Output on macOS ARM64:

```text
--8<-- "example-programs/reference-programs/descriptor_reference/expected-output.txt"
```

## See also

- [`io::file_ref`](file-ref.md)
- [`io::file`](file.md)
- [Module `io`](index.md)
- [Availability and Targets](../../reference/availability-and-targets.md)
