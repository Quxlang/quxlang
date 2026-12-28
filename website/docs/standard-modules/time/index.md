# Time

The `time` module provides civil calendar arithmetic, Unix and atomic timestamps,
native clock readings, monotonic deadlines, [text conversion](text.md) and
[time-zone rules](zones.md). Its dependencies are `std`, `RUNTIME`, `system` and
the target's runtime dependencies.

## Clocks

Each clock namespace declares a distinct `instant` and `duration`. The following
table specifies the portable representations and describes the current native
implementations. The native integer types, units and origins are implementation-defined.

| Namespace | Origin and meaning | Integer and unit |
| --- | --- | --- |
| `time::unix` | 1970-01-01 00:00:00 UTC with 86400 seconds per day | `I64` seconds |
| `time::atomic` | 1958-01-01 00:00:00 TAI | `I128` nanoseconds |
| `time::system` | The adjustable native wall clock | Currently `I128` nanoseconds relative to the Unix epoch |
| `time::monotonic` | A nondecreasing clock with an unspecified origin | Currently `I64` nanoseconds |
| `time::high_resolution` | The Linux raw monotonic clock or the target's monotonic clock | Currently `I64` nanoseconds |

`unix::instant(@seconds value)` constructs a timestamp from an `I64`.
`.seconds()` returns that count. `atomic::instant(@nanoseconds value)` and
`.nanoseconds()` accept and return an `I128`. The Unix interface has whole-second
precision throughout.

Each namespace provides `seconds(value)`, `minutes(value)`, `hours(value)` and
`days(value)`. A day represents 86400 seconds. All clocks except `unix` also
provide `milliseconds(value)`, `microseconds(value)` and `nanoseconds(value)`.
The parameter has the clock's integer type. Each factory returns the corresponding
`duration`. Its `total_seconds()`, `total_minutes()`, `total_hours()`,
`total_days()` and applicable subsecond accessors use the same integer type.
Division discards fractional units toward zero.

Instants and durations support equality and ordering within their respective
types. Subtracting two instants of the same clock returns a duration. Addition
and subtraction of a duration shift an instant. Durations support addition,
subtraction and right-hand integer multiplication and division. These operations
use checked integer arithmetic. The result must fit the destination representation.

### Conversion modes

A duration converts implicitly when the destination represents every source
interval exactly. In the current implementation, every nanosecond duration
can widen to an `atomic` or `system` duration. Unix durations also convert
implicitly to these two types. The two monotonic clock families have mutually
convertible durations.

A conversion to a narrower range requires `AS CHECKED` or `AS ASSUME`.
The checked form detects overflow. The assumed form requires a representable
input. Both exact conversions to Unix durations require an integral number of
seconds. A checked conversion with a fractional remainder raises
`time::inexact_time`. `AS APPROXIMATE` discards the fractional part toward
zero and checks the resulting range.

A Unix instant converts implicitly to a system instant. The reverse conversion
supports the same three explicit modes. An approximate instant conversion selects
the containing Unix second, so one nanosecond before the epoch maps to −1.
Monotonic instants have no conversion to another clock's instant.

### Native acquisition and sleeping

`system::now()`, `unix::now()`, `monotonic::now()` and `high_resolution::now()`
return an instant on Linux, Windows, macOS, FreeBSD and OpenBSD.
`atomic::now(@table table)` uses the supplied leap-second table and preserves
the fractional part of the wall-clock reading. A native clock query failure
raises `RUNTIME_MODULE::clock_failure`. Nanosecond storage does not guarantee
nanosecond clock resolution. Consecutive monotonic readings can be equal.

`time::sleep_until(deadline)` accepts a `monotonic::instant`.
`time::sleep_for(amount)` accepts a `monotonic::duration`. A past deadline
or nonpositive duration returns immediately. The implementation checks the
deadline again after each wakeup. Scheduling can delay completion.

## Civil calendar

The `time::calendar` namespace uses the proleptic Gregorian calendar with
astronomical year numbering. Civil values carry no offset or time zone.

| Structure | Public fields |
| --- | --- |
| `date` | `year I64`, `month U8`, `day U8` |
| `time_of_day` | `hour U8`, `minute U8`, `second U8`, `microsecond U32` |
| `date_time` | `date calendar::date`, `time calendar::time_of_day` |
| `duration` | `years I64`, `months I64`, `days I64`, `microseconds I64` |

The first three structures provide `valid()`. Months start at 1. Each day
must exist in its month. Hours range from 0 through 23, minutes and seconds
from 0 through 59, and microseconds from 0 through 999999. Invalid calendar
operations raise `time::invalid_calendar`.

`is_leap_year(year)` and `days_in_month(@year year, @month month)` describe
the Gregorian calendar. A date provides `day_of_week()` (Monday 1 through
Sunday 7), `day_of_year()` (January 1 is 1) and `days_since_epoch()` (relative
to 1970-01-01). A time of day provides `since_midnight()` in microseconds.

`add_years(count)`, `add_months(count)` and `add_days(count)` return dates.
Year and month adjustments clamp the day to the destination month's last
valid day. Both operations accept an `I64` adjustment. The intermediate
month index uses `I128`, so an adjustment whose month count exceeds the
`I64` range succeeds when the destination year fits in `I64`. A year
outside that range raises an arithmetic overflow.
Adding a calendar duration to a date and time applies years,
months, days and microseconds in order. Microseconds carry across midnight.

`from_unix(@value instant, @offset_seconds offset)` adds a fixed offset.
`to_unix(@value civil, @offset_seconds offset)` subtracts it. The signed
`I32` offset defaults to zero for UTC and must have magnitude below 86400.
A nonzero microsecond field raises `time::inexact_time` on conversion to Unix.

`parse_iso8601(text)` accepts the extended local form
`YYYY-MM-DDThh:mm:ss` with an optional decimal point and one through six
fractional digits. The parser rejects offset suffixes and invalid fields.
`format_iso8601(value)` returns a `std::string` with six fractional digits
when microseconds are nonzero. Both operations require years 0000 through 9999.

The [calendar and timestamp formats](text.md) also support separate dates and times, ISO week dates, nanosecond system timestamps with a numeric offset, and exact duration text. A [time zone](zones.md) supplies offsets from a rule or a transition table.

## Leap-second tables

`time::leap_second_table(@begin first, @end limit, @initial_offset seconds)`
covers Unix seconds in the half-open interval from `first` through `limit - 1`.
The two bounds have type `I64`. The initial `I32` offset is TAI minus UTC in
seconds. Each `.add(@effective second, @offset seconds)` records the new offset
at the first Unix second following a leap. Transitions must increase strictly
inside the interval and change the offset by exactly one second. An invalid
interval or transition raises `time::invalid_leap_table`.

`.to_atomic(value)` accepts a Unix instant. `.to_unix(value)` accepts a TAI
instant at an exact second and raises `time::inexact_time` for a fractional
value. A positive leap inserts a TAI second without a Unix counterpart.
A negative leap removes a Unix second. Either missing counterpart raises
`time::unrepresentable_second`. A reading outside the table raises
`time::outside_leap_table`. Lookup takes linear time in the transition count.
The caller supplies the data, including its validity interval. The module
performs no implicit host database lookup.

## Example

The program converts the last Unix second of 1969 to a civil reading one
hour east of UTC.

```quxlang
--8<-- "example-programs/reference-programs/calendar_time/main.qxs"
```

The program produces the following output.

```text
--8<-- "example-programs/reference-programs/calendar_time/expected-output.txt"
```
