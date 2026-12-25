# `std::fmt`, `std::format_arguments`, and `std::format_value`

Module `std` · source file `format.qxs`

`std::fmt` formats values into an owned [`std::string`](string.md).
`std::format_arguments` writes formatted bytes to a caller-supplied writer.
`std::format_value` writes the bytes of a string literally.
The compiler validates every field, argument, and modifier and lowers each
field to a direct call for the static type of its argument.
[`io::printf` and `io::printfln`](../io/print.md) use the same format
strings to write directly to standard output.

## `std::string_writer`

A default-constructed `std::string_writer` owns an empty `std::string` in its public `text` member. `write_byte(value)` appends a `BYTE` to that string. The writer accepts the output of the formatting functions and of other algorithms that emit bytes. Moving `text` transfers the result to the caller.

## `fmt`

```quxlang
::fmt TEMPLATE(@T:text VALUE STRING_CONSTANT)
  FUNCTION(%...args CONST& AUTO, @KWARGS ...): string
```

The function formats `text` with the supplied arguments and returns the result.

**Template parameters**: `text` is the [format string](#format-string). The
template argument must be a compile-time `STRING_CONSTANT`: a string literal,
as in `std::fmt#("{} items")(% [count])`, or a `STATIC` constant. A runtime
variable of type `STRING_CONSTANT` is rejected.

**Parameters**: `args` is the positional argument pack, written as a
`% [...]` group. `KWARGS` receives every named argument, written as
`@name value`. Each argument is evaluated exactly once, in the order in which
the call lists the arguments, regardless of the order or the number of the
fields that select the argument.

**Return value**: A `std::string` that contains the formatted bytes.

**Compilation errors**: The conditions listed under
[Compile-time validation](#compile-time-validation) apply.

**Target restrictions**: The function has no target restriction and is also
usable during compile-time evaluation.

## `format_arguments`

```quxlang
::format_arguments TEMPLATE(@T:text VALUE STRING_CONSTANT)
  FUNCTION(%output MUT& AUTO, %...positional CONST& AUTO, @KWARGS ...)
```

The first positional argument is a mutable writer with a `write_byte` member
that accepts a `BYTE`. The remaining positional arguments and all named
arguments follow the [format string rules](#format-string) of [`fmt`](#fmt).
Positional field zero selects the first argument after the writer.

```quxlang
std::format_arguments#("{0} = {value:X}")(% [output, "mask"], @value 255 AS U8);
```

The call writes `mask = FF` directly to `output`. The function constructs no
intermediate string. The caller controls flushing. If `write_byte` throws,
the exception propagates and the writer can contain a partial result.

## `format_value`

```quxlang
::format_value FUNCTION(@output MUT& AUTO, @value STRING_CONSTANT)
::format_value FUNCTION(@output MUT& AUTO, @value CONST& AUTO(text_type))
  ENABLE_IF(SAME_TYPES(text_type, string))
```

Both overloads write each byte of `value` in order, including braces and
embedded zero bytes. The writer requirements, flushing behavior, and
exception behavior are the same as for [`format_arguments`](#format_arguments).

## Format string

A format string is a sequence of literal bytes and replacement fields.

```text
format-string  = { literal-byte | "{{" | "}}" | field } ;
field          = "{" [ selector ] [ ":" [ "." digits ] [ style ] ] "}" ;
selector       = digits | name ;
style          = "d" | "b" | "B" | "o" | "x" | "X" | "f" | "F" | "e" | "E" ;
```

A literal byte other than `{` and `}` is copied to the output unchanged,
including a zero byte. The sequence `{{` produces one `{`, and the sequence
`}}` produces one `}`.

### Argument selection

The selector of a field determines the argument that the field formats. A
selector extends to the first `:` or `}` and must not contain `{`.

| Selector | Selected argument |
| --- | --- |
| Empty, as in `{}` | The next positional argument. The first such field selects index zero, and each further field selects the next index. |
| Decimal digits, as in `{1}` | The positional argument with that zero-based index. |
| Any other text, as in `{name}` | The named argument whose name equals the selector exactly. |

A format string must not combine empty selectors with decimal selectors. Named
selectors may be combined with either positional form. One argument may be
selected by several fields. Every positional argument and every named argument
must be selected by at least one field.

### Default formatting

A field without a style formats its argument according to the static type of
the argument. A type that is absent from the following table is not
formattable.

| Argument type | Output |
| --- | --- |
| `STRING_CONSTANT` | The bytes of the string, unchanged. |
| `std::string` | The bytes of the string, unchanged. |
| `BOOL` | `true` or `false`. |
| Integral type of any width (`IS_INTEGRAL`) | Decimal digits, preceded by `-` for a negative value. |
| Numeric literal | The exact decimal spelling of the constant; the literal `1.50` is written as `1.50`. |
| `F32`, `F64` | Decimal notation with six fractional digits. A nonzero value with a magnitude below 0.0001, or with a magnitude of at least 10^16, is written in scientific notation with six fractional digits and an exponent that carries a sign and no padding, as in `1.000000e+30`. |

A NaN is written as `nan` without a sign. An infinity is written as `inf` or
`-inf`. A negative zero is written with its sign, as in `-0.000000`.

### Integer styles

An integer style requires an argument of an integral type or an integer literal.

| Style | Output |
| --- | --- |
| `d` | Decimal. |
| `b`, `B` | Binary. |
| `o` | Octal. |
| `x` | Hexadecimal with the digits `a` through `f`. |
| `X` | Hexadecimal with the digits `A` through `F`. |

The output carries no radix prefix and no padding. A negative value is written
as `-` followed by the digits of its magnitude; the minimum value of a signed
type is formatted correctly. An integer literal is converted exactly,
independently of the width of any machine integer type.

### Floating-point styles

A floating-point style requires an argument of type `F32` or `F64`, or a
numeric literal. A numeric literal is converted to `F64` before formatting.

| Style | Output |
| --- | --- |
| `f` | Fixed notation: integer digits, a decimal point, and the fractional digits. |
| `F` | Fixed notation; an infinity is written as `INF` and a NaN as `NAN`. |
| `e` | Scientific notation: one integer digit, the fractional digits, `e`, an exponent sign, and at least two exponent digits, as in `1.250000e+01`. |
| `E` | Scientific notation with `E`; an infinity is written as `INF` and a NaN as `NAN`. |

The optional precision `.digits` precedes the style and specifies the number
of fractional digits, from zero through eighteen. The default precision is six.
With a precision of zero, the output contains no decimal point. A precision
requires one of the four floating-point styles.

The conversion is exact: the function computes the decimal digits from the
binary value with integer arithmetic and rounds the final digit to the nearest
value. A value that lies exactly halfway between two candidates is rounded
away from zero, so `-2.5` with `{:.0f}` produces `-3`.

### Compile-time validation

Each of the following conditions is a compilation error.

- A field selects a positional index that is not supplied, or a name that
  matches no named argument.
- A positional argument or a named argument is selected by no field.
- The format string combines empty selectors with decimal selectors.
- A field is not terminated by `}`, a `}` appears without a matching `{` and
  is not doubled, or a selector contains `{`.
- A style is not one of the ten listed styles, or a byte other than `}`
  follows the style.
- A precision has no digits, exceeds eighteen, or accompanies a style other
  than `f`, `F`, `e`, or `E`.
- An integral argument carries a floating-point style, or an `F32` or `F64`
  argument carries an integer style.
- A numeric literal whose decimal spelling is not an integer carries an
  integer style.
- An argument of type `STRING_CONSTANT`, `std::string`, or `BOOL` carries a
  style.
- An argument has a type that is not formattable.
- The format string is not a compile-time constant.

## Example

```quxlang
--8<-- "example-programs/reference-programs/format_example/main.qxs"
```

Output:

```text
--8<-- "example-programs/reference-programs/format_example/expected-output.txt"
```

## See also

- [`std::string`](string.md)
- [`io::buffered_writer` and standard streams](../io/buffered-io.md)
- [Call Arguments](../../reference/call-arguments.md)
- [Variadic Packs](../../reference/variadic-packs.md)
- [Templates](../../reference/templates-and-value-parameters.md)
- [Primitive Types and Literals](../../reference/primitive-types-and-literals.md)
