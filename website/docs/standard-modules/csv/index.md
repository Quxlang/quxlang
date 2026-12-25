# Module `csv`

The `csv` module reads and writes delimited byte records with the quoting rules of [RFC 4180](https://www.rfc-editor.org/rfc/rfc4180.html). It imports `io` and `std`. A `csv::row` is a `std::dynarr#std::string`. A `csv::table` is a `std::dynarr#csv::row`. Each row owns its field data.

```quxlang
IMPORT csv;
IMPORT io;

VAR source io::byte_reader :(@input "name,score\nSmith,42\n");
VAR records csv::reader;
VAR fields csv::row;
VAR output io::byte_writer;
VAR writer csv::writer :(@delimiter ';');
LOOP WHILE (records.read(@input source, @row fields)) DO {
  writer.write(@row fields, @output output);
}
```

## Input

`parse(input)` accepts an `io::buffer_const_ref` and returns a complete table. Reader options can follow `@ARG input`. The streaming form uses `reader.read(@input source, @row fields)` with any source providing `read_byte(value)`, including [`io::byte_reader`](../io/byte-streams.md) and [`io::buffered_reader`](../io/buffered-io.md). Each successful call returns `TRUE` and reuses the destination's field storage. End of input before a record returns `FALSE` and preserves the preceding row.

A line feed or a carriage return followed by a line feed ends an unquoted record. The final record can end at end of input. An empty input has zero records. A blank line contains one empty field. A delimiter at the end of a record introduces a final empty field. All spaces are significant. A double quote at field start opens a quoted field. Inside a quoted field, a pair of double quotes denotes one literal quote. Embedded delimiters, carriage returns and line feeds are preserved.

The `reader` constructor accepts the following optional arguments.

| Argument | Contract |
| --- | --- |
| `@delimiter BYTE` | The separator defaults to comma. Zero, a double quote, a carriage return and a line feed are invalid. |
| `@strict_width BOOL` | The default `TRUE` requires every subsequent row to match the first row's field count. |
| `@max_record_bytes SZ` | The bound covers the encoded record, including quotes and delimiters and excluding its line ending. |
| `@max_fields SZ` | The bound limits the number of fields per record. |

Both bounds default to the maximum `SZ`. Reading takes linear time in the input size. The streaming reader uses constant state in addition to the destination row and source.

## Output

`format(rows)` returns an owning string. Writer options can follow `@ARG rows`. `writer.write(@row fields, @output destination)` accepts a range of strings or string views whose end supports subtraction from its beginning. The destination supplies `write_byte(value)`. Each call writes one complete record with a line ending. A row must contain at least one field.

The `writer` constructor accepts `@delimiter` and `@strict_width` with the same defaults as a reader. `@crlf BOOL` defaults to `TRUE` and selects CRLF. A false value selects LF. `@quote_all BOOL` defaults to `FALSE`. A field that contains a delimiter, line break or double quote always receives quotes. The writer doubles embedded quotes. It checks the width before writing the first byte.

## Errors

`csv::error` carries a `code`, zero-based `record` and `field` numbers and a zero-based input byte `offset`. The record number and offset use `U64` on every target. The field number uses `SZ`. A width error reports the observed field count. Configuration errors and writer errors have offset zero. A read error can leave a partially written row. A writer failure can leave a prefix in the output. Underlying I/O exceptions propagate.

| `csv::error_code` | Condition |
| --- | --- |
| `invalid_delimiter` | The configured delimiter is invalid. |
| `misplaced_quote`, `unterminated_quote`, `trailing_data` | A quote occurs in an unquoted field, a quoted field is incomplete, or data follows a closing quote. |
| `invalid_line_ending` | A carriage return outside quotes lacks a following line feed. |
| `wrong_field_count` | A row violates the width contract. |
| `record_too_large`, `too_many_fields` | The reader encountered data beyond the configured limit. |

## Totals by name

This program reads one row at a time. [Unicode case folding](../unicode/index.md) gives both spellings of `Straße` the same key. A [flat map](../std/associative-containers.md) collects the totals in key order.

```quxlang
--8<-- "example-programs/reference-programs/csv_totals/main.qxs"
```

```text
--8<-- "example-programs/reference-programs/csv_totals/expected-output.txt"
```
