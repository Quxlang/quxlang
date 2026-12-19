# Module `xml`

Module `xml` · source files `attribute_index.qxs`, `reader.qxs`, `syntax.qxs` and `writer.qxs`

The module implements a UTF-8 XML 1.0 subset. It handles XML declarations,
elements, attributes, character data, CDATA sections, comments, processing
instructions, numeric character references and the five predefined entities.
Names preserve their prefixes. The reader performs no namespace resolution.
It rejects document type declarations and external entities.

## `xml::reader`

```quxlang
::event ENUM [start_element, end_element, text, comment, processing_instruction, end_document];
::reader STRUCT ROOTED
.CONSTRUCTOR FUNCTION(@input io::buffer_const_ref)
.next FUNCTION() MUT: event
```

The input must remain valid and immutable throughout the reader's lifetime.
`next()` advances one event. An empty element produces both start and end
events. Consecutive text events can arise from ordinary character data and
CDATA sections. The end of the document requires one complete root element.

| Member | Applicable event and result |
| --- | --- |
| `name()` | Element name or processing instruction target. |
| `text()` | Decoded character data, comment text or processing instruction data. |
| `attribute_count()` | Number of attributes on the current start element. |
| `attribute_name(index)`, `attribute_value(index)` | Name or decoded value in source order, starting at zero. |
| `attribute(name)` | The value of the named attribute. |

All returned byte ranges reference the current event until the next call to
`next()`. The reader and writer grow their stacks with the number of open
elements. Both index the current start tag's attribute names in an AVL tree.
Named lookup and duplicate detection use a logarithmic number of name
comparisons. The reader provides constant-time indexed access in source order.

## `xml::writer`

```quxlang
::writer STRUCT ROOTED
.CONSTRUCTOR FUNCTION(@output MUT& io::byte_writer)
```

The writer references an [`io::byte_writer`](../io/byte-streams.md).
End tags reuse the opening names stored in the output. The caller must
keep that output intact until `finish()`.
`start(name)` opens an element. `attribute(@name name, @value value)`
adds a unique attribute before the first child or text. `text(value)`
writes escaped character data. `comment(value)` and
`processing_instruction(@target name, @value value)` validate their
respective delimiters. `end()` closes the innermost element. `finish()`
requires one completed root element.

`xml::write_escaped(@value text, @output bytes, @attribute TRUE)`
escapes a double-quoted attribute value. The default `@attribute FALSE`
selects character data. Input ranges must be independent of the output.
A failure can leave a partial document in the destination.

## Exceptions

`xml::error` distinguishes `syntax`, `invalid_character`, `invalid_name`,
`duplicate_attribute`, `missing_attribute`, `unsupported_declaration`,
`unknown_entity`, `mismatched_element` and `invalid_sequence`.
Malformed UTF-8 can throw `io::invalid_unicode`.

## Example

The writer escapes an ampersand in an attribute. The reader compares the decoded value during traversal.

```quxlang
--8<-- "example-programs/reference-programs/xml_events/main.qxs"
```

### Output

```text
--8<-- "example-programs/reference-programs/xml_events/expected-output.txt"
```
