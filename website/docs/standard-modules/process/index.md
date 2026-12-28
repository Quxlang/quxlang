# Module `process`

The `process` module starts child programs, collects their exit status and transfers bytes through pipes. A `command` describes an invocation. Each successful call to `start` creates a distinct `subprocess` that owns the child and any requested parent endpoints.

The bundle maps `process: {source: process}` alongside the dependencies of [`io`](../io/index.md). Source files import the module with `IMPORT process;`. The declarations reside in `modules/process/sources`.

## Current process

[Arguments and environment](arguments.md) specifies the read-only `process::arguments` and `process::environment` interfaces.

`process::id()` and `process::parent_id()` return native process identifiers as `I32`. A parent identifier can refer to a process that has exited. The operating system may reuse identifiers. `process::working_directory()` names the [current directory operation](../io/filesystem-operations.md) and returns an `io::native_path`.

`process::usage()` returns a `process::resource_usage` snapshot. The `user_nanoseconds` and `kernel_nanoseconds` fields give cumulative CPU time for the process across its threads. The `peak_resident_bytes` field gives the maximum resident set reported by the operating system. All three fields have type `U64`. The time resolution depends on the operating system. Native query errors raise `process::error`.

## Commands

In this example, `report_path` names a program that generates a summary. The command captures up to 65,536 bytes of output.

```quxlang
VAR report process::command :(@executable report_path);
report.argument("--summary");
VAR result := report.output(@max_bytes 65536);
```

The constructor takes `@executable std::string`. The command stores its own strings and supports copying. Concurrent launches can use the same command while its fields remain unchanged.

| Member | Contract |
| --- | --- |
| `executable std::string` | The executable path also supplies argument zero. An absolute path gives the same selection independently of the working directory. |
| `arguments std::dynarr#std::string` | The sequence contains the remaining arguments in order. |
| `argument(@ARG:value std::string)` | The function appends one argument. An empty string contributes one empty argument. |
| `directory std::string` | The empty string selects the parent's working directory. A nonempty string selects the child's initial working directory. The parent retains its own working directory. |
| `environment std::optional#(std::dynarr#std::string)` | An empty optional selects the inherited environment. An engaged optional replaces the entire environment, including when the sequence is empty. |

Each environment entry has the form `NAME=value` with a nonempty name. The value may be empty and may contain additional equals signs. Environment names must be unique. The following change supplies exactly one environment entry for subsequent launches.

```quxlang
report.environment.emplace();
report.environment.value().push_back("REPORT_FORMAT=text");
```

The module takes an explicit executable path and passes arguments literally. It performs no shell expansion or executable search.

### Starting and collecting a command

```quxlang
.start FUNCTION(@standard_input redirection DEFAULT(stream::discard),
  @standard_output redirection DEFAULT(stream::discard),
  @standard_error redirection DEFAULT(stream::discard)) CONST: subprocess

.run FUNCTION() AUTOASYNC CONST: exit_status

.output FUNCTION(@combined BOOL DEFAULT(FALSE),
  @max_bytes SZ DEFAULT((0 AS SZ) #!!)) AUTOASYNC CONST: captured_output
```

`start` returns the subprocess once the program has launched. `run` uses the default redirections and waits for completion. `output` drains standard output before waiting. The returned `captured_output` contains `bytes io::buffer` and `status process::exit_status`. The default setting discards standard error. With `@combined TRUE`, standard error and standard output share one pipe. The resulting byte sequence follows the order of writes to that pipe.

The capture limit defaults to the largest `SZ`. A limit of zero permits only empty output. The first read that would exceed the limit throws `process::output_limit_exceeded`. Stack unwinding disposes of the child. Capture uses space proportional to the retained bytes plus a fixed transfer buffer. A descendant that retains a writer can delay EOF even after the direct child exits.

### Standard streams

Each redirection accepts a `process::stream` value or an [`io::io_descriptor_ref`](../io/io-descriptor-ref.md).

| Redirection | Child and parent behavior |
| --- | --- |
| `stream::discard` | Standard input immediately returns EOF. Standard output and standard error discard all bytes. This is the default for each stream. |
| `stream::inherit` | The child receives a copy of the corresponding open standard stream. |
| `stream::piped` | The child receives a synchronous endpoint. The parent receives the opposite endpoint in the returned subprocess. |
| `stream::merge_output` | Standard error uses the same destination as standard output. This setting is valid only for `@standard_error`. |
| `io::io_descriptor_ref` | The child receives a copy of the specified descriptor. The caller retains ownership. The access mode, file offset and blocking behavior follow the original resource. |

The caller keeps each inherited or explicitly supplied descriptor open and unchanged through synchronous or asynchronous launch. A child that expects synchronous standard I/O requires a compatible descriptor. The module copies caller-supplied sources before creating new redirections. A descriptor can supply several streams.

## Subprocesses

A `process::subprocess` is move-only. Its `standard_input` member is a `pipe_writer`. Its `standard_output` and `standard_error` members are `pipe_reader` objects. Only streams selected with `stream::piped` have an open parent endpoint. Merging standard error leaves `standard_error` closed. Each endpoint can move independently.

| Member | Contract |
| --- | --- |
| `id(): I32` | The result identifies the original direct child. The identifier can be reused after collection. |
| `try_wait(): std::optional#exit_status` | An empty optional indicates that the child is running. A completed child supplies its final status. |
| `wait(): exit_status` | The call waits for termination and collects the status. Repeated and concurrent calls return the same status. |
| `terminate(): BOOL` | The call requests termination of the direct child. The child may exit before it can perform cleanup. |
| `kill(): BOOL` | The call requests forced termination of the direct child. |

A termination request returns `TRUE` if it succeeds and `FALSE` if the parent has already collected the child. Neither operation waits for completion. A request can race with normal exit, so only a wait establishes the final status.

Destruction or replacement of a live subprocess requests forced termination and waits for its direct child. This cleanup can block. Descendants remain independent. A moved-from or default-constructed subprocess has no child. Operations that require a child throw `process::error` on such an object.

The `exit_status` fields are `exit_code I32`, `signal I32` and `core_dumped BOOL`. For a normal exit, `exit_code` holds the program's result and `signal` is zero. When a signal terminates the child, `signal` records its number and `core_dumped` records whether termination produced a core dump. The `success()` method returns `TRUE` when both the signal and exit code are zero. A nonzero exit code is an ordinary result.

## Pipes

A default-constructed `process::pipe` creates an open `reader` and `writer`. A default-constructed `pipe_reader` or `pipe_writer` alone is closed. All three types are move-only. Each open endpoint owns its descriptor.

| Member | Contract |
| --- | --- |
| `is_open(): BOOL` | The result reports ownership of an open endpoint. |
| `descriptor(): io::io_descriptor_ref` | The result references the endpoint without extending its lifetime. |
| `close(): BOOL` | The operation relinquishes ownership and reports whether the close succeeded. Destruction closes an open endpoint. |
| `reader.read(@buffer io::buffer_ref): SZ` | The operation reads one available prefix. For nonempty storage, zero indicates EOF. |
| `reader.read_bytes(@buffer_ref io::buffer_ref, ...): VOID` | The operation fills the selected range. |
| `reader.read_bytes_partial(@buffer_ref io::buffer_ref, ...): SZ` | The result is the size of one available prefix. |
| `reader.read_bytes(...)`, `reader.read_bytes_partial(...)` with a size and no view | The result is an owning `io::buffer` containing the received prefix. An allocating read requires `@max_bytes` or `@exact_bytes`. |
| `writer.write_bytes(@buffer_ref io::buffer_const_ref): SZ` | The operation writes the entire source and returns its size. |
| `writer.write_bytes_partial(@buffer_ref io::buffer_const_ref): SZ` | The result is the size of the prefix written by one successful transfer. |

The two `read_bytes` families accept an optional `@max_bytes SZ` or `@exact_bytes SZ`. The former bounds the selected destination, and the latter requires sufficient storage. An oversized exact count throws `io::invalid_transfer_size` before any transfer. An optional `@read_count WRITE& SZ` receives the number of transferred bytes and permits early EOF. Otherwise, early EOF throws `io::unexpected_eof`. A partial read accepts a nonempty short prefix. An empty selected range always completes without transferring data.

Both write methods also accept `@buffer bytes` by value. This form owns
its storage through completion. Explicit submission uses the same size,
ownership and early EOF rules as a direct call.

The reader observes EOF after every copy of the writer closes and the reader consumes all buffered data. Writes to a broken pipe report a transfer error.

### Direct pipelines

A `process::pipeline` owns a synchronous pipe for two children. The `read_end()` and `write_end()` methods return descriptor references. The parent closes its two copies together with `close()` after both launches. Retaining the parent's writer can prevent the consumer from observing EOF.

The following example connects two `process::command` values. The consumer reads the producer's output and writes its own output to the parent's standard output.

```quxlang
VAR channel process::pipeline;
VAR reader := consumer.start(@standard_input channel.read_end(),
  @standard_output process::stream::inherit);
VAR writer := producer.start(@standard_output channel.write_end());
channel.close();
VAR producer_status := writer.wait();
VAR consumer_status := reader.wait();
```

## Asynchronous operations and concurrency

An [`io::async_runtime`](../io/async-runtime.md) coroutine uses the same `start`, `run`, `output`, `wait` and pipe transfer calls. Launch occupies a file worker until the program starts or the launch fails. Process waits and pending pipe transfers leave that worker available for other requests.

| Explicit submission | Result |
| --- | --- |
| `command.submit_start(@runtime runtime, ...)` | A `std::future#subprocess` delivers the new owner. The submission copies the command and accepts the same redirections as `start`. |
| `subprocess.submit_wait(@runtime runtime)` | A `std::future#exit_status` delivers the status. The operation retains the process state through completion. Destruction of the subprocess still terminates a running child. |
| `pipe_reader.submit_read_bytes(@runtime runtime, @buffer_ref bytes, ...)` | A `std::future#VOID` reports completion of the selected range. |
| `pipe_reader.submit_read_bytes_partial(@runtime runtime, @buffer_ref bytes, ...)` | A `std::future#SZ` delivers the size of the received prefix. |
| `pipe_reader.submit_read_bytes` or `submit_read_bytes_partial` with a size and no view | A `std::future#io::buffer` delivers the received bytes. |
| `pipe_writer.submit_write_bytes(@runtime runtime, @buffer_ref bytes)` | A `std::future#SZ` delivers the total written byte count. |
| `pipe_writer.submit_write_bytes_partial(@runtime runtime, @buffer_ref bytes)` | A `std::future#SZ` delivers the written prefix size. |

The runtime, transfer endpoint, buffer storage and any output count must remain valid until the operation completes. Discarding a future does not cancel the operation. Concurrent reads require separate destination storage. Moving, closing, destroying or reassigning an endpoint requires exclusive access. Wait and termination calls can run concurrently on a stable subprocess.

Concurrent launches through the module inherit only the selected standard streams. The module has exclusive responsibility for collecting its children. Other code must neither collect those children nor change the inherited environment or working directory during launch. External launchers that inherit all open resources require synchronization with the module's launches.

Pipes have finite capacity. A parent that supplies large input while the child produces output must write and drain concurrently. The parent closes its input writer after the final write. Separate output and error pipes require independent readers. A wait alone neither drains streams nor closes the input writer. `output(@combined TRUE)` provides a single drain for programs that need no input.

## Errors and availability

A failed launch releases all temporary descriptors and collects any child already created. Launch and process-control errors throw `process::error`. Its `code I32` field identifies the failure. Paths, arguments and environment entries cannot contain embedded zero bytes. String conversion can throw `io::invalid_unicode`.

Pipe transfers can throw `io::transfer_failure` or `io::incomplete_write`. Asynchronous operations also propagate errors from the runtime.

The compile-time constant [`process::supported`](../../status/standard-modules.md#module-process) indicates whether the module provides subprocess and pipe operations.

## Example

The program starts a second invocation of itself with a literal argument. One runtime worker services both the pipe read and the exit wait.

```quxlang
--8<-- "example-programs/reference-programs/subprocess_pipe/main.qxs"
```

### Output

```text
--8<-- "example-programs/reference-programs/subprocess_pipe/expected-output.txt"
```
