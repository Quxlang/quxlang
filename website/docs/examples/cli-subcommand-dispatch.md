# Subcommand and option parsing

The program declares a parent command with a repeatable flag and a child subcommand with a typed
option and positional argument, parses an explicit token sequence, and handles an unknown option
error. The program demonstrates [`cli::parser`](../standard-modules/cli/index.md#declarations),
[`cli::result`](../standard-modules/cli/index.md#parsing-and-results), and
[`cli::error`](../standard-modules/cli/index.md#errors).

```quxlang
--8<-- "example-programs/programs/cli_subcommand_dispatch/main.qxs"
```

The program prints the following output.

```text
--8<-- "example-programs/programs/cli_subcommand_dispatch/expected-output.txt"
```

## Explanation

`tool` declares the top-level command and a repeatable `-v` / `--verbose` flag. `build_cmd`
declares a child parser with an unsigned integer option (`--jobs` / `-j`) and a required
positional argument (`target`), then transfers ownership to `tool` through
`tool.add_command(MOVE(build_cmd))`.

Calling `tool.parse(@arguments tokens)` parses the supplied array of
[`std::string_view`](../standard-modules/std/views.md) tokens without reading process arguments
or writing to standard streams. Grouped short flags (`-vv`) increment the occurrence count to 2,
the `"build"` token selects the child command, `--jobs=8` parses as `U64`, and `"release"`
populates the positional `target`.

Passing an undeclared `--unknown` option throws `cli::error` with
`cli::error_code::unknown_option`, the offending option `name`, and its zero-based token `index`.
The [`CATCH` clause](../reference/exceptions.md#typed-matching) reports the rejected token.
