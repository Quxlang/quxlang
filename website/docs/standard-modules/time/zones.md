# Time zones

`time::time_zone` owns either a fixed offset, a recurring rule or decoded time-zone transitions. The caller chooses the zone data. Construction copies the required information. Lookups require no file access or environment lookup.

```quxlang
IMPORT time;

VAR eastern time::time_zone :(@posix "EST5EDT,M3.2.0,M11.1.0");
VAR local := time::calendar::parse_iso8601("2024-11-03T01:30:00");
VAR first := eastern.to_unix(@ARG local, @choose time::ambiguity::earliest);
VAR last := eastern.to_unix(@ARG local, @choose time::ambiguity::latest);
TEST_ASSERT(last - first == time::unix::hours(1));
```

## Construction

| Form | Interpretation |
| --- | --- |
| `(@offset_seconds offset, @abbreviation name)` | The `I32` offset is in seconds east of UTC and must be between −89999 and 93599 inclusive. The optional string defaults to empty. |
| `(@posix rule)` | The `std::string_view` supplies a recurring rule with a standard abbreviation and offset, optionally followed by a daylight abbreviation, offset and two transitions. |
| `(@tzif bytes)` | The `std::string_view` supplies a complete [TZif](https://www.rfc-editor.org/rfc/rfc9636.html) file. The reader accepts versions 1 through 4 with Unix transition times. |

A POSIX rule uses the opposite sign convention for offsets. For example, `EST5` denotes five hours west of UTC. Names contain at least three ASCII letters or a bracketed spelling such as `<+0530>`. A daylight offset defaults to one hour ahead of standard time. A daylight rule requires both transition dates. `Jn` counts days from one and skips February 29. `n` counts from zero and includes February 29. `Mm.w.d` specifies month, occurrence and weekday, with Sunday zero and occurrence five denoting the last such day. A transition defaults to 02:00 local wall time before the change. A slash introduces an explicit time. Extended transition hours can range from −167 through 167.

The TZif reader selects the 64-bit block when present and checks lengths, indices, flags and strictly increasing transition times. It uses the first type before the first transition and the footer rule from the last transition onward. With no transitions it uses the footer rule or type zero. Leap-adjusted TZif files have a separate time scale and raise `time::zone_error::leap_adjusted_data`. The [leap-second table](index.md#leap-second-tables) supplies atomic-time conversion.

## Conversion

`info_at(instant)` returns a constant reference to a `time::zone_info` for a `time::unix::instant`. Its fields are `offset_seconds I32`, `abbreviation std::string` and `daylight BOOL`. The reference requires the owning zone to stay alive and unmodified. `to_local(instant)` applies that offset and returns a `time::calendar::date_time`. A lookup performs binary search on transitions or evaluates a bounded set of recurring rules.

`to_unix(@ARG local, @choose choice)` tests candidate offsets against the zone and returns a Unix instant. It checks at most one candidate per stored time type. A nonzero microsecond raises `time::inexact_time`. An invalid civil date or time raises `time::invalid_calendar`. A backward offset change can give more than one match. The default `time::ambiguity::reject` raises `time::zone_error::ambiguous_time`. The alternatives `earliest` and `latest` select the corresponding instant.

## Zone errors

| `time::zone_error` | Condition |
| --- | --- |
| `invalid_data` | The fixed offset or binary zone data is invalid. |
| `invalid_rule` | A supplied rule or nonempty footer cannot be parsed. |
| `leap_adjusted_data` | A TZif block contains leap-second corrections. |
| `unavailable` | The selected designation is `-00` or the requested instant is at or beyond the last transition with no footer rule. |
| `nonexistent_time` | A forward offset change skips the requested local time. |
| `ambiguous_time` | More than one instant matches and the caller selected rejection. |
