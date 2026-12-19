# Runtime pools and timers

Module `io` · source files `runtime_pool.qxs` and `timer_queue.qxs`

The declarations are available on Linux, FreeBSD, OpenBSD, macOS and Windows.

## `io::runtime_pool`

```quxlang
::runtime_pool STRUCT ROOTED
.CONSTRUCTOR FUNCTION(@workers SZ, @partitions SZ DEFAULT(1), @entries U32 DEFAULT(256),
  @cooperative BOOL DEFAULT(FALSE))
.size FUNCTION() CONST: SZ
.select FUNCTION(@ARG:sequence SZ) CONST: MUT& async_runtime
```

The pool distributes `workers` over `partitions` independent
[asynchronous runtimes](async-runtime.md). Each partition has a scheduler
and a native I/O processor. The first partitions each receive one extra
worker if the division has a remainder. The worker count excludes any
additional file workers. Each runtime receives the same `entries` and
`cooperative` values. Cooperative io_uring scheduling requires regular
kernel transitions by every submitting thread.

The constructor throws `io::async_error::initialization_failed` if the
partition count is zero or exceeds the worker count. Runtime construction
can also fail. `size()` reports the partition count. `select(sequence)`
returns the runtime at `sequence % size()` in constant time. The pool
must outlive all users of that runtime.

## `io::timer_queue`

```quxlang
::timer_queue STRUCT ROOTED
.CONSTRUCTOR FUNCTION()
.after FUNCTION(@milliseconds U32) MUT: std::future#VOID
.delay FUNCTION(@milliseconds U32) ASYNC MUT
```

The queue uses one waiting thread and a heap of monotonic deadlines.
`after` returns a future for a relative interval. `delay` suspends the
current coroutine until its future becomes ready. Expiration makes a
continuation eligible to run. Scheduling can delay its execution.

The waiting thread removes a bounded batch of deadlines that have already
expired at the sampled time. It releases the queue mutex before making the
futures ready. A single expired deadline is published immediately.

Insertion and removal take logarithmic time in the number of pending timers.
The queue accepts concurrent registrations. Its owner stops submissions
before destroying it. Destruction wakes and joins the waiting thread.
Pending futures report `std::broken_promise`.

The [QUIC dispatcher](../quic/index.md) uses the queue to advance recovery
and idle deadlines during gaps in network traffic.
