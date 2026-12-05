# Coroutine I/O concurrency benchmark

This benchmark compares how Quxlang coroutines on `io::async_runtime2` and Go
goroutines scale from 1 to 4,096 concurrent clients. The default sweep uses 1,
16, 64, 256, 1,024, and 4,096 clients. Each run reports throughput and the highest
tested concurrency that completed and verified for each workload and language.

| Workload | One operation | Work per client |
| --- | --- | --- |
| `file-read` | One 4 KiB positioned read | One task reads its own page in a shared, cached regular file. Each read checks its length and two page markers. |
| `file-write` | One 4 KiB positioned write | One task writes its own page in a shared, preallocated regular file. Each write checks its length. The runner verifies the whole file after the sample. |
| `tcp-echo` | One one-byte request and response | One connection per client and two tasks per connection. Each client verifies the echo before sending the next request. |

Every task in the cohort reaches its start point before the timer starts. File
tasks and TCP clients wait for the coordinator to release them. TCP servers can
begin waiting for input before the clients send. Timing includes release,
execution, and joining. File preparation, socket setup, task creation, and
runtime construction are outside timing. File writes use buffered filesystem I/O
without a durability flush. TCP uses IPv4 loopback and each runtime's default
socket options. The server closes each connection first after timing, allowing
later samples to reuse client ports.

Quxlang uses its runtime defaults of one scheduler worker per online logical
CPU. On Linux with epoll, the positioned file pool has one worker slot per online
physical core. The macOS positioned file fallback pool has two worker slots.
Go uses its normal runtime defaults. The report records the actual
`GOMAXPROCS` and Quxlang worker configuration. The number of live tasks is
independent of the number of scheduler workers.

Go's positioned file operations call `pread` and `pwrite` from the goroutine.
Quxlang submits an asynchronous transfer and delivers completion through the
runtime. The macOS kqueue backend can route individual file transfers through
its blocking worker pool. On macOS, Go registers persistent readiness watches
when a TCP connection opens. Quxlang registers a one-shot watch when an
operation would block, so the TCP timing includes those registrations.

## Run

From the repository root, with Go and Python 3 installed:

```sh
cbuild build -c Release -t quxlang -w misc/build
python3 quxlang/benchmarks/coroutine_io/run.py
```

The runner supports native macOS ARM64 and Linux ARM64 or x64. It builds
Quxlang in Release with DEFAULT steppings and uses Go's standard optimized build.
To select a Release compiler outside the default cbuild location, pass `--qxc`.

```sh
python3 quxlang/benchmarks/coroutine_io/run.py --verify-only
python3 quxlang/benchmarks/coroutine_io/run.py --workloads tcp-echo \
  --concurrency 1024 4096 10000 --timeout 60
```

Each implementation calibrates its iteration count at each concurrency level.
The defaults are three samples of at least three measured seconds each.
`--repetitions` and `--min-seconds` adjust sampling. `--timeout` sets an optional
limit per sample process. The runner attempts to raise its soft descriptor limit
within the host's hard limit for TCP. It reports failed levels and continues the
sweep.

The terminal reports median operations per second. The highest completed level
is bounded by the levels tested and the host's resources. `results.json`
records each level's task count, raw samples, backend, and errors.
`--verify-only` writes `verification.json` after short correctness runs.
The default report directory is `tmp/coroutine-io`.

## Persistent TCP reads on macOS

The Quxlang executable accepts `tcp-echo-persistent` for a comparison with
`tcp-echo`. Both workloads run the same echo loop and use the same socket write
operation. The persistent variant installs one kqueue read watch per endpoint
and reports the time to install and retire the cohort's watches separately.
The last output line gives the backend, scheduler worker count, and elapsed
nanoseconds for the echo loop. For example, these commands perform 16,000
verified echoes per run with the default scheduler.

```sh
./coroutine_io tcp-echo 16 1000 /dev/null
./coroutine_io tcp-echo-persistent 16 1000 /dev/null
```

Setting the `std` module option `coroutine_diagnostics` to `true` in the
benchmark build configuration adds process-wide counts of read registrations,
reads that would block, poller returns, direct child handoffs, and queued
children. Throughput runs use the default value of `false`.
