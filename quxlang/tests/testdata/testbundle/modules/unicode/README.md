# Unicode data

The module uses Unicode 18.0.0. Its checked-in `sources/tables.qxs` contains character attributes, case mappings, decomposition sequences and canonical composition pairs. The [Unicode License v3](LICENSE.txt) covers the data.

The generator takes the [Unicode 18.0.0 UCD archive](https://www.unicode.org/Public/18.0.0/ucd/UCD.zip) and an output path. It checks the archive digest before reading the data. From the repository root, the following command regenerates the file.

```sh
go run misc/unicode_tables/main.go tmp/UCD.zip quxlang/tests/testdata/testbundle/modules/unicode/sources/tables.qxs
```

Each printable digit stores six bits with a bias of 48. A string constant contains up to 128 fixed-width records. Property lookup uses a page directory, shared pages of property indices and a table of unique records. Sorted mapping records use a scalar key or a pair of 21-bit scalars. Mapping values contain either one scalar or a tagged offset and length into a shared sequence pool. The generator expands recursive decompositions. Runtime normalization orders and composes across the boundaries of those expansions.

The Unicode release tests use `NormalizationTest.txt`, `CaseFolding.txt` and `auxiliary/GraphemeBreakTest.txt` from the same archive. The folding data uses status C and F for default full case folding.
