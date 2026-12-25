# Module `cli`

The `cli` module declares and parses a command line. It accepts arguments from an explicit range or [`process::arguments`](../process/arguments.md). The module returns help text and structured errors to the caller. Applications can use [`io`](../io/print.md) to write the resulting text.

```quxlang
IMPORT cli;
IMPORT std;

VAR tool cli::parser :(@program "copy");
tool.add_option(@name "verbose", @short_name 'v', @repeatable TRUE);
tool.add_option(@name "jobs", @short_name 'j', @kind cli::kind::unsigned_integer);
tool.add_positional(@name "source");
tool.add_positional(@name "destination");
VAR tokens [4]std::string_view :["-vv", "--jobs=4", "in", "out"];
VAR options := tool.parse(@arguments tokens);
TEST_ASSERT(options.count("verbose") == 2);
TEST_ASSERT(options.get#U64("jobs") == 4);
```

## Declarations

`cli::parser(@program name, @description text, @automatic_help enabled)` owns its declarations. The description defaults to an empty string. Automatic help defaults to `TRUE` and declares `-h` and `--help`. The program name identifies this command in its usage text and in its parent parser.

| Member | Arguments |
| --- | --- |
| `add_option` | `@name std::string`, `@kind cli::kind`, `@short_name BYTE`, `@required BOOL`, `@repeatable BOOL`, `@description std::string` |
| `add_positional` | `@name std::string`, `@kind cli::kind`, `@required BOOL`, `@repeatable BOOL`, `@description std::string` |
| `add_command` | A child `cli::parser` passed by value. |
| `help` | No arguments. The result is an owning `std::string`. |

Each name is nonempty, contains only ASCII letters, digits, underscores and hyphens, and starts with a character other than a hyphen. Options and positionals require distinct names within a parser. Each nonzero short name is a distinct ASCII letter or digit. A zero short name, the default, selects only the long spelling. Descriptions default to empty strings.

An option defaults to an optional flag. A positional argument defaults to required text and must take a value. Repeatability defaults to `FALSE`. Required positionals precede optional positionals. Only the last positional can repeat. A command with children accepts options and a required subcommand in place of positionals. Child command names must be distinct.

| `cli::kind` | Result |
| --- | --- |
| `flag` | Each occurrence stores `TRUE` as a `BOOL`. |
| `text` | A `std::string` stores the argument bytes. |
| `integer`, `unsigned_integer` | Decimal parsing yields `I64` or `U64` respectively. |
| `real` | [Decimal conversion](../std/numeric-conversions.md) yields `F64`. |
| `help` | The parser sets the optional help string and stops consuming tokens. Help options must be optional and nonrepeating. |

## Parsing and results

`parse()` processes the current process arguments starting at index one. `parse(@arguments range)` processes every string or string view in the supplied range. The range excludes the launcher. Both return a `cli::result` with independent storage.

Long options accept `--name`, `--name=value` and `--name value` as appropriate. Short flags can be grouped. A short option that takes a value consumes the rest of the group, after an optional equals sign, or the next token. A separate value can begin with a hyphen. A single hyphen is an operand. The delimiter `--` ends option recognition for the current command. The first operand of a command with children selects the child after checking the parent's required options. Each child has its own option declarations. A help request bypasses the remaining requirements of the selected command.

`arguments` stores a `std::dynarr#cli::argument` in input order. Each entry records its canonical `name`, zero-based token `index`, command `depth`, `positional` flag and a typed `value` in an inline variant. A separate option value uses the index of the option. `commands` records the selected child names. `help` is a `std::optional#std::string`. The parser performs no input or output while processing explicit arguments.

`count(name)` counts occurrences across the selected commands. `get#T(@ARG name, @occurrence n)` returns a constant reference to the occurrence's payload. The occurrence defaults to zero. The reference requires the corresponding record to remain alive and at the same address. Both functions scan the stored occurrences. Option lookup scans declarations for the current command.

## Errors

`cli::error` owns the affected `name` and supplies a `code` and `index`. Token indices start at zero and exclude the launcher. A `missing_value` error identifies the option token. For example, a lone `--count` option that requires a value has index zero. When the parser reaches the end of input, `required_argument` and `required_command` use the number of supplied tokens. A missing parent option detected during subcommand selection uses the subcommand token's index. Declaration errors use index zero.

| `cli::error_code` | Condition |
| --- | --- |
| `invalid_declaration`, `duplicate_name` | An invalid name, ordering, kind or combination of declarations, or a duplicate spelling. |
| `unknown_option`, `unknown_command` | An option or child command has no matching declaration. |
| `missing_value`, `unexpected_value` | An option lacks its argument or a flag has an attached long-option value. |
| `invalid_value`, `out_of_range` | A numeric token violates the syntax or exceeds the destination range. |
| `repeated_argument`, `unexpected_argument` | A single-use option repeats or an operand lacks a declaration. |
| `required_argument`, `required_command` | An expected argument or subcommand is absent. |
| `missing_argument`, `wrong_type` | A lookup requests an absent occurrence or an incompatible payload type. |

## Configuration defaults

The program reads the worker count and timeout from a [TOML document](../toml/index.md). A command-line option can override the worker count. The output shows a run with no arguments.

```quxlang
--8<-- "example-programs/reference-programs/configuration_options/main.qxs"
```

```text
--8<-- "example-programs/reference-programs/configuration_options/expected-output.txt"
```
