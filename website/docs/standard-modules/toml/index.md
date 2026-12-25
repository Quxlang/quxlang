# Module `toml`

The `toml` module reads and writes [TOML 1.1.0](https://toml.io/en/v1.1.0) configuration documents. It imports `std`, `io` and `time`. The result owns the keys, strings, arrays and tables.

```quxlang
IMPORT toml;
IMPORT std;

VAR config := toml::parse("[server]\nport = 8080\ntls = true\n");
VAR server MUT& toml::table := config.at(@key "server").get#toml::table();
server.at(@key "port").get#I64() := 8443;
VAR text std::string := toml::format(config);
```

## Values

A `toml::table` is a `std::map#[std::string:toml::value]`. A `toml::array` is a `std::dynarr#toml::value`. A default-constructed `toml::value` contains an empty table. Each other constructor selects one alternative. The `type()` method reports its `toml::kind`. The `get#T()` method returns a reference with the mutability of the value. A mismatched type raises `toml::error` with code `wrong_type`.

| Constructor argument | Type for `get#T()` | Kind |
| --- | --- | --- |
| `@table` | `toml::table` | `table` |
| `@array` | `toml::array` | `array` |
| `@string` | `std::string` | `string` |
| `@integer` | `I64` | `integer` |
| `@floating` | `F64` | `floating` |
| `@boolean` | `BOOL` | `boolean` |
| `@date_time` | `toml::date_time` | `date`, `local_time`, `local_date_time` or `offset_date_time` |

An array can contain elements of different kinds. Key lookup compares UTF-8 bytes exactly. Each period in a bare dotted key selects a level of nested tables. A quoted key can contain a literal period.

The `date_time` structure stores `type`, a `time::calendar::date` in `date`, a `time::calendar::time_of_day` in `time`, a `U16` nanosecond remainder in `nanosecond_remainder`, an `I16` count of minutes east of UTC in `offset_minutes` and a `BOOL` flag `unknown_offset` for `-00:00`. The parser truncates fractional seconds beyond nine digits. Omitted seconds have value zero. The `valid()` method checks the fields applicable to the selected kind. The `instant()` method converts an offset date-time to a `time::system::instant`. Other kinds raise `wrong_type`.

## Input

`parse(@ARG text, @max_depth 128)` accepts a `std::string_view` and returns a `table`. The parser accepts an initial UTF-8 byte order mark. It normalizes multiline string newlines to line feeds. Dotted keys, inline tables, headers and arrays of tables follow the TOML definition rules. Each array or table below the root adds one level of depth. An array of tables adds two levels. The optional `@max_depth` argument bounds this depth.

The parser accepts signed 64-bit integers and binary64 floating values, including explicit infinities and NaNs. A finite decimal outside the range of binary64, including a nonzero value that rounds to zero, raises `out_of_range`. The calendar accepts years 0000 through 9999 and seconds 00 through 59.

## Output

`write(@document fields, @output writer, @max_depth 128)` emits UTF-8 bytes through `writer.write_byte(byte)`. `format(@ARG fields, @max_depth 128)` returns a `std::string`. The depth limit follows the input rule. The writer emits key-value pairs in lexical key order, followed by child tables and arrays of tables in lexical key order. It quotes keys when required and writes fractional seconds to their significant precision. A mixed array represents nested tables inline. Serialization preserves values and omits comments, whitespace and source spelling. A failed write can leave a prefix in the destination.

## Errors

A `toml::error` contains `code`, `offset`, `line` and `column`. The zero-based byte offset identifies the point where parsing detected the error. Lines and byte columns start at one. Errors outside parsing have offset zero, line one and column one.

The `error_code` enumeration distinguishes `syntax`, `invalid_unicode`, `invalid_escape`, `invalid_number`, `out_of_range`, `invalid_date_time`, `duplicate_key`, `conflicting_table`, `depth_limit` and `wrong_type`. Allocation and writer failures propagate to the caller.
