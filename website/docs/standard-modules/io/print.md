# `io::print`, `io::println`, `io::printf`, and `io::printfln`

Module `io` · source file `print.qxs`

A source file imports these functions with `IMPORT io;`. Each call writes
to standard output and flushes the stream. The formatted functions share
the [format string syntax](../std/format.md#format-string) and compile-time
checks of [`std::fmt`](../std/format.md#fmt).

| Function | Text | Appends a newline |
| --- | --- | --- |
| [`print`](#print) | Literal | No |
| [`println`](#println) | Literal or empty | Yes |
| [`printf`](#printf) | Formatted | No |
| [`printfln`](#printfln) | Formatted | Yes |

On Linux, BSD, macOS, and Windows, the functions use a buffered writer
for [`io::standard_output`](buffered-io.md#standard_output) and propagate
[native write failures](buffered-io.md#flush). On the JVM, the functions
write to the Java standard output stream and throw the `I32` value `1`
if the stream reports an error.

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
::print FUNCTION(@ARG:text STRING_CONSTANT)                                                    // (1)
::print FUNCTION(@ARG:text CONST& AUTO(text_type)) ENABLE_IF(SAME_TYPES(text_type, std::string))    // (2)
```

1. Writes the bytes of a string constant to standard output.
2. Writes the bytes of a `std::string` to standard output.

Both overloads flush the output before returning and append no newline. Both
overloads write braces literally.

## `println`

```quxlang
::println FUNCTION()                                                                          // (1)
::println FUNCTION(@ARG:text STRING_CONSTANT)                                                 // (2)
::println FUNCTION(@ARG:text CONST& AUTO(text_type)) ENABLE_IF(SAME_TYPES(text_type, std::string))  // (3)
```

1. Writes one newline byte to standard output.
2. Writes the bytes of a string constant followed by one newline byte.
3. Writes the bytes of a `std::string` followed by one newline byte.

The function flushes the output before returning. The text is written without
format interpretation.

## Example

```quxlang
--8<-- "example-programs/reference-programs/format_example/main.qxs"
```

The program writes the following output.

```text
--8<-- "example-programs/reference-programs/format_example/expected-output.txt"
```
