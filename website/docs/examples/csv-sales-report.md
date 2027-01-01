# Sales report from quoted CSV records

The program streams RFC 4180 CSV records with quoted commas and escaped double quotes, totals the
numeric column, and re-exports the table with semicolon delimiters and LF line endings. The
program demonstrates [`csv::reader`](../standard-modules/csv/index.md#input),
[`csv::writer`](../standard-modules/csv/index.md#output),
[`io::byte_reader`](../standard-modules/io/byte-streams.md#iobyte_reader), and
[`std::parse_integer`](../standard-modules/std/numeric-conversions.md).

```quxlang
--8<-- "example-programs/programs/csv_sales_report/main.qxs"
```

The program prints the following output.

```text
--8<-- "example-programs/programs/csv_sales_report/expected-output.txt"
```

## Explanation

`io::byte_reader` presents the input string constant as a byte source. `csv::reader` reads one
record at a time into `row`, reusing the row's field storage on each iteration and enforcing
strict column widths by default. Quoted fields preserve embedded commas (`Switch, 8-port`) and
unescape doubled quotes (`Cable "Cat6"`).

`csv::writer` is configured with `@delimiter ';'` and `@crlf FALSE`. Because the delimiter is a
semicolon, `Switch, 8-port` no longer requires quotes in the exported output, whereas
`Cable "Cat6"` still requires quotes and doubled internal quotes.

After skipping the header record (`record_count > 0`), `std::parse_integer#I64` converts the
third column of each data row into an `I64` value, and `+?` accumulates the total. Finally, a
[`std::string_view`](../standard-modules/std/views.md) over `output.bytes()` prints the
reformatted CSV text.
