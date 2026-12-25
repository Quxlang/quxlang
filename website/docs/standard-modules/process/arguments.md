# Arguments and environment

The `process` module supplies read-only access to the arguments and environment of the calling process. The argument count includes the launcher at index zero. User arguments start at index one.

```quxlang
IMPORT process;

VAR count := process::arguments::count();
VAR home := process::environment::get("HOME");
IF (home.has_value()) {
  VAR path := home.value();
}
```

## Target availability

| Interface | Linux, FreeBSD, OpenBSD and macOS | Windows | JVM |
| --- | --- | --- | --- |
| `arguments::count` and `arguments::at` | Yes | Yes | Yes |
| `arguments::address_at` and `arguments::view_at` | Yes | Yes | No |
| `environment::get` and `environment::entries` | Yes | Yes | No |
| `environment::count` and `environment::at` | Yes | No | No |

## Arguments

```quxlang
::arguments NAMESPACE
{
  ::count FUNCTION(): SZ
  ::view_at FUNCTION(@index SZ): std::string_view
  ::address_at FUNCTION(@index SZ): ADDRESS
  ::at FUNCTION(@index SZ): std::string
}
```

`arguments::count()` returns the number of arguments. Each index must be less than that count. The functions check the index when `ASSERT_ENABLED` is active. Access outside the range has undefined behavior when checking is disabled.

`arguments::view_at(@index i)` returns a [string view](../std/views.md) of the native argument, excluding its terminating zero. The view is valid for the lifetime of the process. Finding the end of the argument takes linear time.

`arguments::address_at(@index i)` returns the address of the first byte of the zero-terminated native argument. The address is valid for the lifetime of the process. The argument bytes are read-only. The expression `IBC_PUN#(CONST=>>BYTE)(@ADDR address)` provides indexed access to the bytes.

`arguments::at(@index i)` copies one argument into a [string](../std/string.md). The copy excludes the terminating zero. Linux, macOS, FreeBSD and OpenBSD preserve the bytes from the program entry point. Windows converts the UTF-16 arguments from `CommandLineToArgvW` to UTF-8 on first access. A conversion failure throws the native error number as `U32`. The JVM supplies Java strings, which `at` converts into UTF-8.

Counting arguments and obtaining addresses take constant time after initialization. The Windows runtime initializes the argument table in time and space proportional to the total argument length. Copying one argument takes time proportional to its length.

## Environment

```quxlang
::environment NAMESPACE
{
  ::get FUNCTION(@ARG:name std::string_view): std::optional#std::string
  ::entries FUNCTION(): std::dynarr#std::string
  ::count FUNCTION(): SZ
  ::at FUNCTION(@index SZ): ADDRESS
}
```

`environment::get(name)` accepts a string view and returns an [optional](../std/optional.md) containing a copy of the value. A missing variable gives an empty optional. A present variable with an empty value gives an engaged optional containing an empty string. The name must be nonempty and contain neither an equals sign nor a zero byte. An invalid name raises `process::error`.

`environment::entries()` copies named entries in native order. The first equals sign separates the name and value. Values may contain additional equals signs. Windows drive-state entries with an empty name are excluded. The returned sequence can initialize [`command.environment`](index.md#commands). Changes to the sequence affect only the copy.

Unix targets compare names byte for byte. Windows uses the native case-insensitive lookup and converts between UTF-8 and UTF-16. Invalid Unicode raises `io::invalid_unicode`. Native lookup and enumeration failures raise `process::error`. A lookup scans at most the environment and allocates storage for the copied result and any required encoding conversion. Enumeration takes time and storage proportional to the total length of the entries.

`environment::count()` counts native entries before the null pointer. `environment::at(@index i)` returns the address of the zero-terminated entry at that index. The index must be less than the native count. An enabled `ASSERT` checks this requirement. The native table can include entries without a valid name. Linux obtains the count during startup. FreeBSD and OpenBSD initialize the count on first access. macOS counts the entries of the current table on each call.

The native entry addresses refer to the environment supplied by the operating system. External code that replaces the environment can invalidate them. Calls that scan native entries require the table and its entries to remain valid during the scan.

## Example

The program reports the number of user arguments and prints each argument.

```quxlang
--8<-- "example-programs/reference-programs/process_arguments_example/main.qxs"
```

A run without user arguments produces the following output.

```text
--8<-- "example-programs/reference-programs/process_arguments_example/expected-output.txt"
```

## See also

- [Standard output](../io/print.md)
- [Program startup and runtime hooks](../../reference/program-startup-and-runtime-hooks.md)
- [External memory](../../reference/external-memory.md)
