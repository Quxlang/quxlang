# `io::async_controller`

Module `io` · source file `async_controller.qxs`

`io::async_controller` adapts file and socket calls and schedules child invocations on the owning [I/O runtime](async-runtime.md). Each coroutine invocation receives its own controller.

## Declaration

```quxlang
::async_controller INCLUDE_IF(OS_IS_LINUX || OS_IS_MACOS || OS_IS_BSD || OS_IS_WINDOWS) TEMPLATE(@T TYPE) STRUCT
{
  .scheduling BASE std::thread_pool_cort_controller#T;
}
```

`T` is the coroutine's declared result type and may be `VOID`. The base supplies continuation handling, result and exception delivery, and ordinary function dispatch. [Thread-pool controller](../std/thread-pool-coroutine.md#stdthread_pool_cort_controller)

## Members

```quxlang
.CONSTRUCTOR FUNCTION(@runtime MUT& async_runtime)
.io_runtime FUNCTION() CONST: MUT& async_runtime
```

The constructor references the runtime. The runtime outlives the controller and every invocation that it schedules. The `io_runtime` member returns a mutable reference to the owning runtime, which a coroutine can use to construct a native request in its frame.

| Hook | Behavior |
| --- | --- |
| `CO_GO` | Launches a child on the owning runtime and returns a future for its result. An optional task group tracks completion. |
| `CO_FUNCTUM_CALL` | Forwards an ordinary call expression to the coroutine-call protocol before overload selection. |
| `CO_COROUTINE_CALL` | Adapts supported file and socket calls, schedules a matching child coroutine on the current runtime, or dispatches an ordinary function through the base controller. |
| `CO_CALL_CTOR` | Schedules a coroutine constructor with the caller-owned destination as its receiver. |
| `CO_CALL_DTOR` | Schedules a coroutine destructor on the current runtime. |

## Call interception

The controller extracts a bound receiver from the argument pack. It recognizes file byte-transfer members by callable identity and constructs the runtime's file operation. For a socket receiver, it selects the socket's runtime-aware overload when the caller has not supplied an explicit runtime argument. The invoking frame awaits the resulting operation. [File call interception](async-runtime.md#file-call-interception) · [Socket operations](../net/socket-operations.md#coroutine-form)

For `file` and `file_ref`, the controller also recognizes `information()`, `truncate()` and
`synchronize()` by callable identity. The [path operations](filesystem-operations.md#asynchronous-execution)
select coroutine overloads that keep their path arguments alive during suspension.
The controller adapts [directory iterator](directory-iterators.md#coroutines-and-futures)
increments to the same file worker pool. A buffered increment completes without
submitting work.

A matching nested coroutine runs under a child controller on the same runtime. The caller awaits a `std::task` and resumes with the child's result or exception. An ordinary function executes through the base controller and produces an immediately available result.

## Example

The program launches one coroutine that calls a second coroutine directly,
starts the same coroutine concurrently with `GO`, and starts an ordinary
function with `GO`. All three run on the same runtime.

```quxlang
--8<-- "example-programs/reference-programs/controller_coroutines/main.qxs"
```

Output on macOS ARM64:

```text
--8<-- "example-programs/reference-programs/controller_coroutines/expected-output.txt"
```

## See also

- [`io::async_runtime`](async-runtime.md)
- [`io::file_ref`](file-ref.md)
- [Socket operations](../net/socket-operations.md)
- [`std::thread_pool_cort_controller`](../std/thread-pool-coroutine.md#stdthread_pool_cort_controller)
- [`std::future`](../std/future.md)
- [Thread-pool coroutines](../../reference/thread-pool-coroutines.md)
