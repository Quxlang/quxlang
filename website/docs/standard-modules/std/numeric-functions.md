# Numeric functions

The following functions belong to `std`. [Numeric conversions](numeric-conversions.md) describes text input. [Square root and binary64](math.md) describes square root and representation access.

## Integers and bounds

For a binary integer operation, the type of the first operand determines the result type and the conversion of the second operand. `std::min`, `std::max` and `std::clamp` also accept ordered noninteger values.

| Operation | Result |
| --- | --- |
| `abs(x)` | The function returns the magnitude of `x`. |
| `min(@left x, @right y)`, `max(@left x, @right y)` | The functions return the lesser or greater operand by value. They prefer the first operand on a tie. |
| `clamp(@value x, @lower a, @upper b)` | The function returns `a` below the interval, `b` above it and `x` within it. The bounds must satisfy `a <= b`. |
| `gcd(@left x, @right y)` | The function returns the nonnegative greatest common divisor. Two zeros give zero. |
| `lcm(@left x, @right y)` | The function returns the nonnegative least common multiple. Either zero gives zero. |
| `midpoint(@first x, @second y)` | The function computes the midpoint without overflow. An odd distance rounds toward `x`. |
| `ceil_div(@numerator n, @denominator d)` | The function uses checked integer division and rounds toward positive infinity. |

An unrepresentable magnitude, greatest common divisor or least common multiple raises `ARITHMETIC_OVERFLOW`.

## Bit operations

The count functions return `SZ` and examine the complete representation, including the sign bit. `population_count(x)` counts one bits. `bit_width(x)` gives the index of the highest set bit plus one, or zero for zero. An untyped literal argument to `bit_width` converts to `SZ`. `count_leading_zeros(x)` and `count_trailing_zeros(x)` count consecutive zero bits from the most and least significant ends respectively. Both return the type width for zero.

`next_power_of_two(x)` accepts an unsigned integer and returns the smallest power of two greater than or equal to the argument. Zero gives one. An unrepresentable result raises `ARITHMETIC_OVERFLOW`. `byte_swap(x)` reverses the byte order of an integer whose width is a multiple of eight. Both functions retain the input type.

## Floating-point functions

`std::numbers` declares the `F64` constants `pi`, `e`, `ln2`, `ln10` and `sqrt2`. The functions in this section accept `F64` arguments. The four predicates return `BOOL`. Other results have type `F64`.

| Operation | Result |
| --- | --- |
| `is_nan(x)`, `is_finite(x)`, `is_infinite(x)`, `sign_bit(x)` | Each predicate tests the corresponding representation property. The sign test distinguishes positive and negative zero. |
| `abs(x)`, `copy_sign(@magnitude x, @sign y)` | The result has the magnitude of `x`. The first operation clears the sign and the second copies the sign of `y`. |
| `trunc(x)`, `floor(x)`, `ceil(x)`, `round(x)` | The result rounds toward zero, down, up or to the nearest integer respectively. Ties in `round` round away from zero. |
| `next_after(@from x, @toward y)` | The result is the adjacent value from `x` toward `y`, or `y` when `IEEE_EQUALS(x, y)` holds. Opposite signed zeros therefore produce the destination zero with its sign. A NaN operand gives NaN. |
| `hypot(@x x, @y y)` | The function computes the Euclidean length with scaling to avoid overflow in the intermediate squares. |
| `exp(x)`, `exp2(x)` | The functions compute powers of `e` and two respectively. |
| `log(x)`, `log2(x)`, `log10(x)` | The functions compute natural, binary and decimal logarithms. Either signed zero gives negative infinity. A negative nonzero argument gives NaN. |
| `pow(@base x, @exponent y)` | The function computes `x` raised to `y`. A finite negative nonzero base with a finite nonintegral exponent gives NaN. Either signed zero as the exponent gives one. |
| `sin(x)`, `cos(x)`, `tan(x)` | The functions accept angles in radians. An infinite argument gives NaN. |
| `asin(x)`, `acos(x)`, `atan(x)` | The functions return principal angles in radians. Inverse sine and cosine give NaN outside the closed interval from −1 to 1. |
| `atan2(@y y, @x x)` | The result is the principal angle of the point `(x, y)` in radians, between −π and π. The signs of zero coordinates select the limiting angle. When both coordinates are negative zero, the result is −π. |

Transcendental functions use finite-precision approximations. Callers that compare their results for numerical agreement should account for rounding error.
