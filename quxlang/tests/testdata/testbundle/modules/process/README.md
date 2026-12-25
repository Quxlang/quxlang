# Process module

The `process` module starts child programs, connects their standard streams
and collects their exit status. A source file imports the module with
`IMPORT process;`.

The `arguments` namespace provides indexed command-line arguments.
`environment::get(name)` returns an optional string. An absent name gives
an empty optional and an empty value gives an engaged optional.
`environment::entries()` copies the named entries into an array.
`id()`, `parent_id()`, `working_directory()` and `usage()` describe the
calling process.

A `command` stores the executable path and its literal arguments. In this
example, `report_path` names a program that accepts a `--summary` argument.

```quxlang
VAR report process::command :(@executable report_path);
report.argument("--summary");
VAR result := report.output(@max_bytes 65536);
```

`output` drains standard output and returns its bytes and the child's exit
status. `@combined TRUE` sends both output streams through the same pipe.
A launch failure throws `process::error`. A nonzero exit code is a result.

The `start` method returns a move-only `subprocess`. In this example,
`echo_path` names a program that copies standard input to standard output.

```quxlang
VAR program process::command :(@executable echo_path);
VAR child := program.start(@standard_input process::stream::piped,
  @standard_output process::stream::piped);
child.standard_input.write_bytes(@buffer_ref "hello");
child.standard_input.close();
VAR reply [5]BYTE;
child.standard_output.read_bytes(@buffer_ref io::buffer_ref(@data reply[&0], @size reply.SIZE()));
VAR status := child.wait();
```

By default, the child reads end-of-file on standard input and discards
standard output and standard error. An explicit `stream::inherit` selects
the corresponding standard stream. A descriptor reference selects
an open file or a `pipeline` endpoint. A standalone `pipe` exposes its
`reader` and `writer` to the parent. Every endpoint closes automatically.

The same calls in an `io::async_runtime` coroutine suspend until the
operation completes. The explicit `submit_start`, `submit_wait`,
`submit_read`, `submit_write_bytes_partial` and `submit_write_bytes` members
return futures. A pending transfer requires an open endpoint and live
buffer storage. Large input and output streams require concurrent service.
The parent closes the input writer after its last write and drains the
output before waiting for the child.

A subprocess owns its direct child. Destruction terminates a running child
and collects its exit status. Concurrent waits share that status. The process
module requires exclusive responsibility for collecting its children.
Explicitly redirected descriptors remain open and unchanged through launch.

The [module reference](../../../../../../website/docs/standard-modules/process/index.md)
specifies the operations, ownership rules and concurrency contract.
