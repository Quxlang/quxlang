# Quxlang tutorial

Each lesson contains a complete program, its expected output and a short
exercise. The examples develop a small collection of file records, starting
with a single byte count and ending with a ZIP archive. Each program runs
independently.

| Lesson | Topic |
| --- | --- |
| [01. Variables](01-variables.md) | A program computes the size of a record. |
| [02. Control flow](02-control-flow.md) | A loop counts records that fit within a limit. |
| [03. Functions](03-functions.md) | Named arguments make a size calculation explicit. |
| [04. Arrays and references](04-arrays-and-references.md) | A function reads an array and updates a caller's counter. |
| [05. Structs](05-structs.md) | A record combines a filename, a byte count and an operation. |
| [06. Strings and containers](06-strings-and-containers.md) | A dynamic array collects records and prints a report. |
| [07. Templates](07-templates.md) | A template takes an array length and element type at compile time. |
| [08. Errors and cleanup](08-errors-and-cleanup.md) | An exception identifies an oversized record. |
| [09. Tests](09-tests.md) | A boundary test runs at compile time and at runtime. |
| [10. Byte streams](10-byte-streams.md) | A writer and a reader exchange a length-prefixed message. |
| [11. Compression](11-compression.md) | A program compresses a message and limits its expansion. |
| [12. Archives](12-archives.md) | A program creates a ZIP file and inspects its entries. |

## Running a lesson

QXC compiles a source bundle. A bundle contains a `qxcbuild.yml` file and
a `modules` directory. Each module contains its own `sources` directory.
The build configuration maps logical import names to those directories.

The following Bash commands assume a Linux x86-64 host, a working `qxc`
on the search path and the repository root as the current directory. The
commands create a temporary bundle. The runtime and library sources come
from the same checkout as the examples.

```bash
work=$(mktemp -d)
bundle="$work/bundle"
mkdir -p "$bundle/modules/lesson/sources"
for module in runtime system posix std time io compress crypto archive; do
  cp -R "quxlang/tests/testdata/testbundle/modules/$module" "$bundle/modules/"
done
cat > "$bundle/qxcbuild.yml" <<'YAML'
targets:
  linux-x64:
    platform: linux
    cpu: x64
    backend: llvm
    modules:
      RUNTIME: {source: runtime}
      system: {source: system}
      posix: {source: posix}
      std: {source: std}
      time: {source: time}
      io: {source: io}
      compress: {source: compress}
      crypto: {source: crypto}
      archive: {source: archive}
      lesson: {source: lesson}
outputs:
  program:
    target: linux-x64
    type: executable
    main_module: lesson
  tests:
    target: linux-x64
    type: unit_test_suite
    test_modules: [lesson]
YAML
```

The next commands copy the first program from its Markdown file, compile
the bundle and run the executable in the temporary directory. Changing
`lesson` selects a different chapter. The source file can also be edited
directly between builds.

```bash
lesson=tutorial/01-variables.md
awk '/^```quxlang$/ { code=1; next } /^```$/ { code=0 } code' \
  "$lesson" > "$bundle/modules/lesson/sources/main.qxs"
qxc build "$bundle" "$work/build" linux-x64 &&
  (cd "$work" && ./build/output/program)
```

The `program` output starts at `lesson::main`. The separate `tests` output
collects the lesson's runtime tests. [Lesson 09](09-tests.md) introduces
the command that runs them.
