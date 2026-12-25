# Module `terminal`

The `terminal` module supplies scoped native mode changes, key decoding and [terminal control sequences](https://invisible-island.net/xterm/ctlseqs/ctlseqs.html). The `io` module owns standard stream access, terminal detection and window dimensions. A program can use an ordinary byte writer for terminal sequences.

The program applies a style to the title on a terminal. A redirected stream receives the plain title.

```quxlang
--8<-- "example-programs/reference-programs/terminal_output/main.qxs"
```

```text
--8<-- "example-programs/reference-programs/terminal_output/expected-output.txt"
```

## Native terminals

On Linux, macOS, FreeBSD, OpenBSD and Windows, `io::is_terminal(@file reference)` reports whether an `io::file_ref` supports terminal or console modes. The function returns `FALSE` on a failed query. The result describes the device and does not guarantee support for a particular escape sequence.

`io::terminal_size(@file reference)` returns an `io::terminal_dimensions` record with `U16` fields `rows`, `columns`, `pixel_width` and `pixel_height`. The default file is `io::standard_output()`. A Windows console reports the visible window size. Unavailable pixel dimensions are zero.

Both guards below take `@file io::file_ref`. The caller keeps the file open, nests changes to the same terminal in stack order and coordinates changes with other users of the terminal. The guards have stable addresses. The `restore()` method reports native errors and disarms the guard on success. Destruction attempts restoration during normal exit and exception unwinding. Failed native operations raise `io::filesystem_failure` with the platform error code.

| Guard | Effect |
| --- | --- |
| `terminal::raw_mode` | POSIX raw mode disables line editing, local echo, control-character processing and output postprocessing. One byte satisfies a read. On Windows the mode disables processed, line and echo input and enables virtual terminal input. |
| `terminal::output_mode` | Windows consoles enable processed output and virtual terminal processing. POSIX terminals require a successful settings query. |

The Windows implementation uses [console modes](https://learn.microsoft.com/en-us/windows/console/setconsolemode). Mode changes preserve the console code pages. The key decoder requires UTF-8 input. On POSIX systems, switching line discipline can cause the kernel to reprocess pending input.

## Output

The following operations accept `@output` with a mutable `write_byte(byte)` method. The caller controls flushing. A writer exception can leave an incomplete sequence in the destination.

| Operation | Effect |
| --- | --- |
| `style.apply(@output writer)` | Resets the previous style and selects foreground, background and active attributes. |
| `reset_style(@output writer)` | Restores the default graphic rendition. |
| `cursor_to(@output writer, @row row, @column column)` | Moves to a one-based position. Both coordinates are positive `U16` values. |
| `move_cursor(@output writer, @rows rows, @columns columns)` | Moves by signed `I32` distances. Positive values move down and right. Omitted distances are zero. |
| `clear_line(@output writer)`, `clear_screen(@output writer)` | Erases the complete line or visible display at the current cursor position. |
| `show_cursor(@output writer, @visible flag)` | Shows or hides the cursor. |
| `alternate_screen(@output writer, @enabled flag)` | Selects the alternate or normal screen. |
| `bracketed_paste(@output writer, @enabled flag)` | Requests or disables paste boundary sequences. |

The `style` fields `foreground` and `background` accept a `color`. A default color selects the terminal default. `color(@index index)` selects a palette entry. `color(@red r, @green g, @blue b)` specifies RGB components. Each argument is a `U8`. The Boolean fields `bold`, `faint`, `italic`, `underline`, `inverse` and `strikethrough` select text attributes.

## Input

A `key_decoder` stores a partial character or control sequence in fixed storage. `feed(byte)` returns a `std::optional#terminal::key_event`. An empty result means that more bytes are required. `pending()` identifies an incomplete event. At an application-selected timeout or EOF, `finish()` resolves a lone escape byte to `key::escape`, reports an incomplete control sequence as `key::unknown` and returns an empty result for an idle decoder. Invalid or truncated UTF-8 raises `io::invalid_unicode` and resets the decoder.

`read(@input reader)` calls `reader.read_byte(byte)` until it obtains an event or reaches EOF. It uses `finish()` at EOF. The operation can block after an escape byte. An application with an input deadline can call `feed` and `finish` separately.

A `key_event` records `key`, `scalar U32`, `function_number U8` and Boolean `shift`, `alt` and `control` modifiers. The decoder recognizes UTF-8 characters, escape-prefixed Alt characters, ASCII controls, cursor and editing keys, application cursor sequences, F1 through F12, modifier parameters and bracketed paste boundaries. The transport can give different keystrokes identical bytes. The decoder interprets tab, backspace and enter bytes as their named keys. The `paste_begin` and `paste_end` events mark boundaries. The caller chooses how to handle the enclosed data.

The `key` enumeration contains `character`, `escape`, `enter`, `tab`, `backspace`, `up`, `down`, `left`, `right`, `home`, `end`, `insert`, `delete`, `page_up`, `page_down`, `function`, `paste_begin`, `paste_end` and `unknown`. A `character` carries a Unicode scalar. A `function` carries its number. Unsupported control sequences yield `unknown`.
