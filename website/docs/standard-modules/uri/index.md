# Module `uri`

The `uri` module implements the generic URI reference grammar and resolution rules of [RFC 3986](https://www.rfc-editor.org/rfc/rfc3986.html). It depends on `std`. Parsing works on ASCII bytes and requires no allocation. Components retain their original case, percent escapes and empty delimiters.

```quxlang
IMPORT uri;

VAR parts := uri::parse("https://example.org/a%2Fb?tag=a+b#");
VAR path := uri::percent_decode(parts.path);
TEST_ASSERT(path == "/a/b");
TEST_ASSERT(parts.fragment.value().empty());
VAR target := uri::resolve(@base "https://example.org/a/b", @reference "../c");
TEST_ASSERT(target == "https://example.org/c");
```

## Components

`parse(text)` accepts a `std::string_view` and returns a `uri::reference`. The referenced bytes must outlive the result. Literal separators determine the fields before any decoding.

| Member | Type and meaning |
| --- | --- |
| `scheme` | A `std::string_view` without the colon. An empty view indicates a relative reference. |
| `authority` | A `std::optional#uri::authority`. A leading pair of slashes introduces the authority even when the host is empty. |
| `path` | A `std::string_view` that includes any leading and trailing slashes. |
| `query`, `fragment` | Each field is a `std::optional#std::string_view`. An empty value records an explicit delimiter with no following content. |

`reference.to_string()` reconstructs the spelling as an owning string. When the authority is absent and the path begins with `//`, the serializer prefixes the path with `/.` to preserve the distinction between a path and an authority. For example, resolving `.//server/share` against `file:/a` produces `file:/.//server/share`.

A reference built by assigning fields requires the caller to supply valid encoded components. The module performs generic syntax validation. Scheme-dependent restrictions, host name conversion and network port limits belong to the application protocol.

`parse_authority(text)` takes the bytes between the initial slashes and the next path, query or fragment delimiter. The result is a `std::optional#uri::authority`. An empty optional indicates invalid syntax. `user_info` and `port` are optional string views. The port can be empty or contain decimal digits. `host` is a view without brackets. `kind` is `uri::host_kind::name` for a registered name or dotted IPv4 spelling, `ipv6` for a bracketed IPv6 address or `ipv_future` for an IPvFuture literal. `append_to(@output string)` restores the authority delimiters except the leading slashes.

## Resolution

`resolve(@base absolute, @reference text)` accepts two views and returns an owning string. An explicit scheme selects a new absolute URI. With no scheme, the reference can supply a new authority, an absolute path or a path relative to the base directory. An empty path with no new authority inherits the base path and, if absent, the base query. Only the reference supplies the fragment. `remove_dot_segments(path)` removes literal dot and dot-dot segments, preserving repeated slashes and encoded dots. Both operations take linear time and use storage proportional to the output and intermediate paths.

## Percent encoding and queries

`percent_encode(@ARG text, @component part)` returns an owning byte string with upper-case hexadecimal escapes. The default `uri::component::data` preserves only unreserved bytes. The alternatives `user_info`, `registered_name`, `path_segment`, `path`, `query` and `fragment` preserve the characters allowed literally in those components. The `form` alternative applies the [form encoding character set](https://url.spec.whatwg.org/#application-x-www-form-urlencoded-percent-encode-set) and writes a space as `+`. A percent sign in the input represents a data byte.

`percent_decode(text)` decodes a single layer of escapes. The optional `@form TRUE` also maps a literal plus to a space. A decoded `%2B` always yields a plus. Both functions accept arbitrary byte strings and preserve embedded zero bytes.

`query_reader(@query text)` iterates encoded fields separated by ampersands. `next()` returns a `std::optional#uri::query_field` with a `name` view and an optional `value` view. Only the first equals sign separates a name and value. The reader preserves order, repeated names and empty fields. An empty input produces no fields. Both fields refer to the input bytes. Decoding a field after splitting preserves escaped delimiters as data.

## Errors

`parse` throws `uri::error::invalid_scheme`, `invalid_authority`, `invalid_path`, `invalid_query` or `invalid_fragment` for a malformed component, including malformed escapes within it. `resolve` additionally throws `relative_base` when the base has no scheme. `percent_decode` throws `invalid_escape` for a percent sign without two following hexadecimal digits.

## A document link

The program represents the 16 bytes of a [UUID](../uuid/index.md) as one path segment with the URL-safe [Base64 alphabet](../base64/index.md). It independently encodes the query value and resolves the relative path.

```quxlang
--8<-- "example-programs/reference-programs/document_link/main.qxs"
```

```text
--8<-- "example-programs/reference-programs/document_link/expected-output.txt"
```
