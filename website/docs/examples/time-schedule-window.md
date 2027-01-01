# Schedule window and calendar arithmetic

The program parses an RFC 3339 timestamp with a timezone offset, shifts it by a parsed duration,
and performs civil calendar month arithmetic and ISO week conversion. The program demonstrates
[timestamp and duration text](../standard-modules/time/text.md) and the
[civil calendar](../standard-modules/time/index.md#civil-calendar) in the `time` module.

```quxlang
--8<-- "example-programs/programs/time_schedule_window/main.qxs"
```

The program prints the following output.

```text
--8<-- "example-programs/programs/time_schedule_window/expected-output.txt"
```

## Explanation

`time::parse_rfc3339` converts `"2026-03-15T14:30:00+02:00"` into a `time::system::instant`.
`time::parse_duration` parses `"2h15m30s"` into a `time::monotonic::duration`, which widens
implicitly when added to the system instant. `time::format_rfc3339` formats both instants in UTC
(`Z`), and `time::format_duration` formats the interval alongside its `total_seconds()` count.

For civil calendar calculations, `time::calendar::parse_date` parses `"2026-01-31"` into a
`time::calendar::date`. `add_months(1)` clamps the day to the last valid day of February 2026
(`2026-02-28`). `time::calendar::iso_week` then computes the corresponding ISO week year, week
number, and Monday-based weekday.
