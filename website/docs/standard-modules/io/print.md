# Printing to standard output and standard error

Module `io` · source file `print.qxs`

A source file imports these functions with `IMPORT io;`. Each call writes to the selected stream and flushes it. The formatted functions share
the [format string syntax](../std/format.md#format-string) and compile-time
checks of [`std::fmt`](../std/format.md#fmt).

| Standard output | Standard error | Input | Appends a newline |
| --- | --- | --- | --- |
| [`print`](#print) | `eprint` | Text | No |
| [`println`](#println) | `eprintln` | Text or empty | Yes |
| [`printf`](#printf) | `eprintf` | Formatted | No |
| [`printfln`](#printfln) | `eprintfln` | Formatted | Yes |

The standard error functions accept exactly the arguments of their standard output counterparts. For example, `io::eprintfln#("Invalid port {}")(% [port])` writes a diagnostic including a line feed.

On Linux, BSD, macOS and Windows the functions use a buffered writer for [`io::standard_output`](buffered-io.md#standard_output) or [`io::standard_error`](buffered-io.md#standard_error) and propagate [native write failures](buffered-io.md#flush). On the JVM the functions use the corresponding Java print stream and throw the `I32` value `1` if the stream reports an error.

## `printf`

```quxlang
::printf TEMPLATE(@T:text VALUE STRING_CONSTANT)
  FUNCTION(%...args CONST& AUTO, @KWARGS ...)
```

The function formats `text` with the supplied arguments, writes the result to
standard output, and flushes the output before the function returns. The
function appends no newline. The template parameter, the parameters, and the
compile-time validation are identical to those of [`std::fmt`](../std/format.md#fmt). The
function writes the formatted bytes directly to the output writer without
constructing an intermediate string.

## `printfln`

```quxlang
::printfln TEMPLATE(@T:text VALUE STRING_CONSTANT)
  FUNCTION(%...args CONST& AUTO, @KWARGS ...)
```

The function formats `text` with the supplied arguments, writes the result and
one newline byte to standard output, and flushes before returning. The template
parameter, parameters, and compile-time validation are identical to those of
[`printf`](#printf). The formatted bytes pass directly to the output writer.

## `print`

```quxlang
::print FUNCTION(@ARG:text std::string_view)
```

The function writes the bytes of a string constant, string or view to standard output and flushes the stream. Braces in the text pass through literally.

## `println`

```quxlang
::println FUNCTION(@ARG:text std::string_view DEFAULT(std::string_view()))
```

The function writes the supplied text and one line feed to standard output, then flushes the stream. A call without arguments writes one line feed.

## Example

```quxlang
--8<-- "example-programs/reference-programs/format_example/main.qxs"
```

The program writes the following output.

```text
--8<-- "example-programs/reference-programs/format_example/expected-output.txt"
```
