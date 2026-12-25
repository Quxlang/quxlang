# `std::args` and `std::env`

Module `std` · source file `std.qxs`

The namespaces `std::args` and `std::env` provide read-only access to the
command-line arguments and to the environment entries that the operating
system or the launcher supplied to the process. The functions read values that
the runtime obtains from the native process or JVM launcher. Argument index zero identifies the launcher, and
the arguments that the user supplied begin at index one on every supported
target. Both namespaces are restricted to specific targets; the restrictions
are listed under [Target restrictions](#target-restrictions).

## Declaration

```quxlang
::args NAMESPACE
{
  ::count FUNCTION(): SZ
  ::address_at FUNCTION(@index SZ): ADDRESS
  ::at FUNCTION(@index SZ): string
}

::env NAMESPACE
{
  ::count FUNCTION(): SZ
  ::at FUNCTION(@index SZ): ADDRESS
}
```

## Function summary

| Function | Description |
| --- | --- |
| [`args::count`](#argscount) | Returns the number of arguments, including the launcher. |
| [`args::address_at`](#argsaddress_at) | Returns the address of the null-terminated bytes of one argument. |
| [`args::at`](#argsat) | Returns one argument as an owned string. |
| [`env::count`](#envcount) | Returns the number of environment entries. |
| [`env::at`](#envat) | Returns the address of one environment entry. |

## Target restrictions

Each function selects its implementation with `STATIC_IF` on the target
predicates. A function that has no implementation for the active target
contains `COMPILATION_ERROR ON_LOWER`: the compiler reports the error when a
call of the function remains reachable in the code that is lowered for that
target. A program that does not call the function compiles for that target.

| Function | Linux, FreeBSD, OpenBSD | macOS | Windows | JVM |
| --- | --- | --- | --- | --- |
| `args::count` | Yes | Yes | Yes | Yes |
| `args::address_at` | Yes | Yes | Yes | No |
| `args::at` | Yes | Yes | Yes | Yes |
| `env::count` | Yes | No | No | No |
| `env::at` | Yes | No | No | No |

On Windows, the runtime parses the process command line with
`CommandLineToArgvW` at first use. The runtime converts the individual UTF-16
arguments into null-terminated UTF-8 byte sequences and releases the original
vector. Initialization takes linear time and storage in the total argument
length. The test driver and application code read the same argument storage.
A Windows argument conversion failure throws the native `U32` error number.

The JVM argument test expects one synthetic argument with the value
`quxlang` and carries `KNOWN_BROKEN_IF(ARCH_IS_JVM)`.

A requirement that the source states with `ASSERT` is evaluated only when the
`ASSERT_ENABLED` policy is enabled. A violated requirement that is not
evaluated results in undefined behavior.
[Compilation Policies](../../reference/compilation-policies.md) specifies the
policy defaults.

## Functions of `std::args`

### `args::count` { #argscount }

```quxlang
::count FUNCTION(): SZ
```

**Return value**: The number of process arguments. The count includes the
launcher at index zero, so a process that received no user-supplied argument
reports a count of 1. On Linux, FreeBSD, OpenBSD and macOS targets, the value is the argument
count that the operating system passed to the program entry point. Windows
counts the entries in the parsed command line. The generated Java entry
class supplies the count on JVM targets.

Each call takes constant time after initialization.

### `args::address_at` { #argsaddress_at }

```quxlang
::address_at FUNCTION(@index SZ): ADDRESS
```

**Parameters**: `index` is the zero-based argument index.

**Return value**: The address of the first byte of the argument. The bytes
are terminated by a zero byte and remain valid for the process lifetime.
The address is interpreted with an `IBC` pointer, as in
`IBC_PUN#(IBC CONST=>>BYTE)(@ADDR address)`.

**Checked failures**: The function asserts that `index` is less than the
argument count.

Each call takes constant time after initialization.

Linux, FreeBSD, OpenBSD, macOS and Windows supply argument addresses.

### `args::at` { #argsat }

```quxlang
::at FUNCTION(@index SZ): string
```

**Parameters**: `index` is the zero-based argument index.

**Return value**: A [`std::string`](string.md) that contains a copy of the
argument. On Linux, FreeBSD, OpenBSD and macOS targets, the string contains the bytes of the
argument up to, and not including, the terminating zero byte. Windows uses UTF-8. On JVM targets,
the string contains the UTF-8 encoding of the Java string that holds the
argument.

**Checked failures**: The function asserts that `index` is less than
`count()`.

**Complexity**: Linear in the length of the argument. The function allocates
the storage of the returned string.

## Functions of `std::env`

### `env::count` { #envcount }

```quxlang
::count FUNCTION(): SZ
```

The function returns the number of entries before the terminating null
pointer in the environment vector. Linux counts the entries during startup.
FreeBSD and OpenBSD count the entries on first use and retain the result.

The first access on FreeBSD and OpenBSD takes time proportional to the number
of entries. Subsequent accesses and all accesses on Linux take constant time.

The function is available on Linux, FreeBSD and OpenBSD.

### `env::at` { #envat }

```quxlang
::at FUNCTION(@index SZ): ADDRESS
```

**Parameters**: `index` is the zero-based entry index.

The function returns the address from the environment vector supplied at
program startup. The function copies no bytes and performs no parsing.
`std::env` provides no lookup by variable name and no conversion to
[`std::string`](string.md). By the native process-start
convention, each entry is a null-terminated byte string of the form
`NAME=value`.

**Checked failures**: The function asserts that `index` is less than the
environment entry count.

Access takes constant time after initialization. A checked access can
trigger the initial environment count on FreeBSD and OpenBSD.

The function is available on Linux, FreeBSD and OpenBSD.

## Example

The program reports the number of user-supplied arguments and prints each
argument. The output shown is produced by a run without arguments.

```quxlang
--8<-- "example-programs/reference-programs/process_arguments_example/main.qxs"
```

Output:

```text
--8<-- "example-programs/reference-programs/process_arguments_example/expected-output.txt"
```

## See also

- [`std::string`](string.md)
- [`std::fmt`](format.md) and [standard output](../io/print.md)
- [Target Availability](../../reference/availability-and-targets.md)
- [Failure Statements](../../reference/diagnostics-and-failure.md)
- [Program Startup and Runtime Hooks](../../reference/program-startup-and-runtime-hooks.md)
- [External Memory](../../reference/external-memory.md)
