# Numeric conversions

The conversion functions accept a [`std::string_view`](views.md). Each function parses the complete byte sequence, including any embedded zero bytes. Whitespace, digit separators and trailing characters cause `std::parse_error::invalid_input`. The functions use ASCII syntax independently of the process locale.

```quxlang
VAR mask := std::parse_integer#U16(@ARG "ff00", @base 16);
VAR count := std::parse_integer#I32("-128");
VAR rate := std::parse_float("1.25e-3");
VAR gain := std::parse_float_as#F32(".5");
```

## `std::parse_integer#T`

`T` must be integral. The result has type `T`. An optional `@base U8` selects a radix from 2 through 36 inclusive and defaults to 10. Digits above nine use ASCII letters in either case. The function accepts an optional plus sign, or a minus sign for signed destinations, followed by at least one digit. Radix prefixes have no special meaning. The most negative signed value is representable directly.

## `std::parse_float` and `std::parse_float_as#T`

`parse_float` returns `F64`. `parse_float_as#T` accepts `F32` or `F64` and rounds directly to the requested type. The significand contains at least one decimal digit, an optional leading sign and at most one decimal point. An optional `e` or `E` exponent contains an optional sign followed by one or more decimal digits. Special values such as infinity and NaN have no decimal spelling in this grammar.

The conversion rounds to nearest with ties to even. It preserves the sign of zero and accepts representable subnormal results. Conversion uses bounded automatic storage. Long significands can require a second pass over the input.

## Errors

| `std::parse_error` | Condition |
| --- | --- |
| `invalid_base` | The requested radix lies outside the supported range. |
| `invalid_input` | The token violates the syntax for the requested type and radix. |
| `overflow` | The integer exceeds the destination range or the floating-point result rounds to infinity. |
| `underflow` | A nonzero decimal rounds to zero. |

## ASCII digits and letters

`std::ascii::is_digit`, `is_hex_digit`, `is_letter` and `is_space` classify one `BYTE`. Whitespace comprises byte values 9 through 13 and 32. `to_upper` and `to_lower` convert ASCII letters and preserve every other byte. `digit_value(byte)` returns a `U8` from zero through 35 for decimal digits and letters in either case. It returns 255 for every other byte. `digit_character(@ARG value, @uppercase flag)` requires a `U8` below 36 and returns a `BYTE`. The flag defaults to `FALSE`.
