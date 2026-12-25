# Dates, timestamps and durations

The [`time` module](index.md) distinguishes civil fields, an instant on a clock and a duration. Its text parsers accept a complete `std::string_view`. The formatters return owning `std::string` results.

```quxlang
IMPORT time;

VAR instant := time::parse_rfc3339("1970-01-01T05:29:59.999999999+05:30");
TEST_ASSERT(time::format_rfc3339(instant) == "1969-12-31T23:59:59.999999999Z");
VAR delay := time::parse_duration("1m0.25s");
TEST_ASSERT(delay.total_milliseconds() == 60250);
```

## Calendar fields

`time::calendar::parse_date` accepts `YYYY-MM-DD`. `parse_time` accepts `hh:mm:ss` with an optional decimal point and one through six fractional digits. `parse_iso8601` combines these forms with an upper-case `T`. The corresponding `format_date`, `format_time` and `format_iso8601` functions pad fields to the displayed widths. A nonzero microsecond field produces exactly six fractional digits. An invalid field, unexpected delimiter or year outside 0000 through 9999 raises `time::invalid_calendar`.

`time::calendar::iso_week(date)` returns a `time::calendar::week_date` with `year I64`, `week U8` and `weekday U8`. Week one contains January 4. Monday has weekday one and Sunday has weekday seven. The week year can differ from the calendar year near New Year. `week_date.to_date()` reconstructs a Gregorian date and rejects week 53 when the given year has only 52 weeks.

## System timestamps

`time::parse_rfc3339(text)` accepts the [RFC 3339](https://www.rfc-editor.org/rfc/rfc3339.html) date and second fields with a `T` or `t` separator and a required offset. The offset is `Z`, `z` or a signed `hh:mm`. The result is a `time::system::instant`. Both signed zero offsets map to UTC. The input spelling and the distinction between a known and unknown local offset are lost on conversion to an instant.

Fractional seconds have nanosecond resolution. Additional trailing zeros are valid. An additional nonzero digit raises `time::inexact_time`. The civil calendar accepts seconds through 59. A leap-second spelling, invalid syntax or invalid field raises `time::invalid_calendar`.

`time::format_rfc3339(@ARG instant, @offset_seconds offset)` writes the local date and time at the specified `I32` offset east of UTC. The offset defaults to zero, must be a multiple of 60 and must have magnitude below 86400. Zero produces `Z`. The fraction omits insignificant trailing zeros. A pre-epoch timestamp uses the whole second containing the instant. Invalid offset or calendar fields raise `time::invalid_calendar`. Checked conversions can raise `ARITHMETIC_OVERFLOW` for instants outside the whole-second range.

## Duration text

`time::parse_duration(text)` returns a `time::monotonic::duration`. A single optional leading sign applies to the entire value. Each part consists of a decimal number with at least one digit and a unit. The units are `d`, `h`, `m`, `s`, `ms`, `us`, `µs` and `ns`. One day is exactly 24 hours. The spelling `0` can omit a unit. Whitespace and exponent notation are invalid.

Each part must be exactly representable in nanoseconds. An invalid token raises `time::invalid_duration`, a fractional nanosecond raises `time::inexact_time` and a magnitude outside the signed duration range raises `ARITHMETIC_OVERFLOW`. `time::format_duration(value)` accepts each clock's duration and emits hours, minutes and seconds with up to nine fractional digits. Zero produces `0s`.

## Stopwatch

On targets with `time::monotonic::now()`, a `time::stopwatch` captures its starting instant at construction. `elapsed()` returns the monotonic duration since that instant. `restart()` captures a new starting instant and returns the preceding interval. If the clock read fails, the previous starting instant is preserved.
