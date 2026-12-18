# Quxlang HTTP Arena server

The program runs coroutine listeners for HTTP/1.1, HTTP/2 and HTTP/3.
The server implements the HTTP Arena [baseline](https://http-arena.com/docs/test-profiles/h1/baseline/implementation/),
[JSON over TLS](https://http-arena.com/docs/test-profiles/h1/json-tls/implementation/),
[compressed JSON](https://http-arena.com/docs/test-profiles/h1/json-compressed/implementation/),
[TLS echo](https://http-arena.com/docs/test-profiles/h1/8gbit/implementation/),
[held connections](https://http-arena.com/docs/test-profiles/h1/connections/implementation/),
[HTTP/2 baseline](https://http-arena.com/docs/test-profiles/h2/baseline-h2/implementation/),
[HTTP/3 baseline](https://http-arena.com/docs/test-profiles/h3/baseline-h3/implementation/),
[WebSocket echo](https://http-arena.com/docs/test-profiles/ws/echo/implementation/)
and [unary gRPC](https://http-arena.com/docs/test-profiles/grpc/unary/implementation/)
request shapes. The implementation uses the Quxlang standard modules and
operating system interfaces. The client tools run as separate processes.

**Security and scope.** The Quxlang crypto, TLS and QUIC code is experimental
and has no independent security audit. The listener defaults to loopback.
The benchmark handlers accept complete messages. The server uses the
library defaults for request sizes and idle connections unless a header
budget is supplied. An isolated network confines access
to the load generators when the listener binds to all interfaces.
The local measurements exercise selected workloads. The HTTP Arena
Standard category specifies a standard TLS stack for JSON over TLS.
The custom TLS implementation needs a separate eligibility assessment.

## Release build

The following commands run at the repository root with a Release `qxc`
compiler on the host. The build script requires Python 3.10 or later.
Each `--target` adds one platform and architecture to the same compiler
invocation. Each target sets `build_type: Release`. The server and the
optional test suite inherit the target's compilation policies, default
instruction steppings and LLVM optimization level.

```sh
arena=quxlang/benchmarks/http_arena
work=tmp/http_arena
python3 "$arena/build.py" --qxc misc/build/buildspaces/system-clang/quxlang/Release/qxc \
  --target macos:ARM64 --target linux:ARM64 --target linux:x64 --target windows:x64 \
  --tests --out "$work"
```

The compiler writes `server` and the optional `tests` executable under
`$work/output/<platform>-<cpu>`. Directory names use lowercase letters.
The test executables cover the runtime, `std`, `io`, `compress`, `net` and
the protocol and data modules. Linux outputs run in a matching Linux environment.

## Local inputs

The server reads the [50-item dataset](https://github.com/http-arena/HttpArena/blob/e5ffc442920685d9087cb2b9f22efcfcd7c54629/data/dataset.json)
once at startup. The commands below assume that this file is available at
`$work/dataset.json`. The server accepts a leaf-first PEM certificate chain
and its unencrypted RSA private key in PKCS #1 or PKCS #8 format.

The independent verifier uses only the Go standard library. It can generate
a short-lived loopback certificate and key in a new directory for manual
tests. The build uses Go 1.25 with cgo disabled.

```sh
GOCACHE="$PWD/$work/go-cache" GOTOOLCHAIN=local CGO_ENABLED=0 \
  go build -trimpath -o "$work/verify" "$arena"/verify/*.go
"$work/verify" -identity "$work/localhost"
```

## Running the server

```text
server certificate.pem private-key.pem dataset.json [http-port https-port h2c-port h2-h3-port workers partitions [local|public [static-directory [header-bytes]]]]
```

| Default port | Transport | Protocol |
| --- | --- | --- |
| 8080 | TCP | HTTP/1.1, WebSocket upgrade and HTTP/2 with prior knowledge |
| 8081 | TCP with TLS 1.3 | HTTP/1.1 |
| 8082 | TCP | HTTP/2 with prior knowledge |
| 8443 | TCP with TLS 1.3 | HTTP/2 with ALPN `h2` |
| 8443 | UDP with QUIC v1 | HTTP/3 with ALPN `h3` |

Port zero lets the operating system choose a port for each socket. The
`Listening` line gives the bound ports in the order above. The default
`local` binding uses `127.0.0.1`. The `public` binding selects all IPv4
interfaces.

The optional `header-bytes` argument sets `http::limits.headers` on every
listener. HTTP/1.1 counts the request line and the header section. HTTP/2
and HTTP/3 count decoded fields. The default admits the full `SZ` range.
An empty static directory argument disables file serving.

The listener on port 8080 recognizes the HTTP/2 preface across socket
reads. It accepts ordinary HTTP/1.1 requests, WebSocket handshakes and
cleartext gRPC connections on the same port. The dedicated cleartext
HTTP/2 profiles use port 8082.

`GET /ws` accepts an HTTP/1.1 WebSocket upgrade and echoes complete
text and binary messages. `POST /benchmark.BenchmarkService/GetSum`
accepts unary gRPC calls over cleartext or TLS HTTP/2. The
`grpc::unary_message` adapter decodes a `sum_request` and encodes the
`sum_reply` with the Protocol Buffers message API. The handler adds the
two `int32` fields in a wider type. An out-of-range sum produces gRPC
status 11. The `http`, `protobuf` and `grpc` modules own the framing,
field decoding and completion status.

The optional static directory enables `/static/`. The server uses
`http::static_directory` with one partition per worker and a 4 MiB
content and entry budget per partition. The handler negotiates the
original file and its `.br` and `.gz` siblings on each request. On Linux,
inotify events invalidate a partition before its next lookup. A request
reads the file directly when observation or its partition lock is
unavailable. Larger files can exceed the retention budget.

The directory must be a stable, trusted, flat directory of regular
files such as the upstream `data/static` tree. The directory must exclude
links, devices and other special files. The cache requires local changes
visible to inotify. Remote changes and writes through memory mappings
can escape detection.

The [protocol compliance routes](https://http-arena.com/docs/test-profiles/compliance/)
use the same router and request decoder as the measured routes.
`GET /spec` returns seven bytes of plain text. `HEAD` returns the same
metadata, `OPTIONS` lists the methods in `Allow`, and `POST` echoes the
request body as binary data. `GET` and `POST` on `/spec/headers` return
each received field on a separate line. `OPTIONS *` reports the
server-wide methods. These routes expose request
data, including credentials, to the client. The benchmark requires an
isolated environment and test data.

The HTTP/1.1 size probes expect a server policy that rejects oversized
request lines and field sections. The following invocation sets a 64 KiB
metadata budget for the protocol suites.

```sh
"$work/output/macos-arm64/server" "$work/localhost/server.crt" "$work/localhost/server.key" "$work/dataset.json" \
  8080 8081 8082 8443 4 4 local "" 65536
```

The HTTP/1.1 plaintext listener negotiates gzip for `/json/<count>`
using `http::response.negotiate_gzip`. The handler computes each total
from the request multiplier and serializes every item before compression.
An absent `Accept-Encoding` header selects the identity representation.
The TLS JSON profile sends uncompressed representations.

The worker count defaults to the native thread count. Each worker has
its own runtime partition by default. The partition count may range from
one through the worker count. Linux distributes TCP connections and UDP
flows across partitions with `SO_REUSEPORT`. Each partition accepts and
serves its own connections. The macOS and Windows backends use one queue
per endpoint and distribute accepted TCP connections across partitions.
Each connection's coroutine owns its socket and reuses its parser and
output storage. Each UDP receive queue has a QUIC dispatcher. The
dispatchers share a timer queue.

On Linux the static runtime resolves the kernel’s versioned vDSO clock
entry at startup. Timer deadlines and HTTP dates use the system call
when the entry is unavailable or the clock query fails.

The server requests cooperative completion handling on Linux kernels
that support it. Its event loops enter the kernel during submission and
before waiting. A handler that runs indefinitely without entering the
kernel can delay that thread's completions. A worker can batch io_uring
submissions after 10 milliseconds of continuous activity. The
`io::async_io_batch_idle_threshold` module option sets this interval in
milliseconds. The worker flushes each partial batch before waiting and
starts a new interval when it wakes.

The Linux runtime selects epoll when io_uring setup fails. A comparison
build can force epoll by setting the `io` module declaration in
`qxcbuild.yml` to `io: {source: io, options: {linux_use_io_uring: false}}`.
The `@cooperative` argument to `io::runtime_pool` controls the io_uring
completion policy independently of submission batching.

```sh
server="$work/output/macos-arm64/server"
"$server" "$work/localhost/server.crt" "$work/localhost/server.key" "$work/dataset.json"
```

| Request | Result |
| --- | --- |
| `GET /baseline11?a=13&b=42` | The decimal sum `55`. |
| `POST /baseline11?a=13&b=42` with body `20` | The decimal sum `75`. HTTP/1.1 supports Content-Length and chunked bodies. |
| `GET /baseline2?a=1&b=1` | The same arithmetic handler on the multiplexed profiles. |
| `GET /json/5?m=7` | The first five records with `total = price × quantity × 7`, enclosed in an object with `items` and `count`. |
| `POST /json?k=1` with body `[1,[2,3,4],5]` | The JSON value `[1,5,[2,4,3]]`. Each array is reversed and then rotated right by one position. |
| `POST /echo` | The request body as `application/octet-stream`. |
| `GET /delay/17` | The plaintext HTTP/1.1 listener returns `17` after a coroutine timer waits at least 17 milliseconds. |
| `GET /static/reset.css` | The selected representation of the current file, with its media type and `Vary: Accept-Encoding`. |

The JSON handler computes the derived field and serializes the typed items
for each request. The JSON writer escapes the fixed member names at compile
time. The count ranges from one through the number of records.
Omitting `m` selects a multiplier of one. An empty `m=` returns status
400. Numeric inputs are unsigned decimal integers with checked arithmetic.

The POST handler calls `request.json_body()` to parse the dynamic tree,
applies `json::document.reorder_arrays` to every array, and passes the
document to `response.send(@json value)`. The rotation count defaults
to zero. Each nonempty array uses the count modulo its own length.

## Interoperability checks

The verifier generates a temporary identity and launches a server on
ephemeral loopback ports. It checks response contents, pipeline ordering,
fragmentation, binary bodies, malformed messages, TLS authentication,
HTTP/2 stream multiplexing and HTTP/3 packet recovery. It sends a
64 KiB header field and an HTTP/1.1 body larger than 8 MiB. It also starts
a listener with a 512-byte header budget and checks the exact boundary.
The verifier checks the UTC date on all three HTTP versions. The TLS client
checks binary echoes around 64-, 256- and 512-byte record boundaries. An HTTP/2
test completes 513 concurrent requests in reverse order and releases
their responses with a flow-control update. Another test reduces the
window of a partially written response and resets a second stream.
The QUIC tests overlap two fragmented handshakes with the same original
destination ID on distinct paths while a third client closes its socket
before receiving a response. The HTTP/3 client drops the first packet of a
three-stream response and checks the recovered bodies. It releases 32 blocked
responses in reverse order by granting credit to one stream at a time.
Uploads skip packet numbers to exercise sparse acknowledgement ranges and
require multiple stream and connection credit updates. A 2 MiB binary echo
checks the complete response and the advertised 1,200-byte UDP payload limit
across several thousand datagrams. Two further connections advertise a
1,360-byte limit. One drops the path probe. The other acknowledges the
probe and then drops every datagram above 1,200 bytes. Both connections
must deliver a complete 13,000-byte echo. The TLS client checks
single-suite offers for AES-GCM and ChaCha20-Poly1305, server identities
with 2048-, 2053-, 3072-, 4096- and 4097-bit RSA keys, and rejection of
a private key with a corrupt CRT coefficient.
The verifier decodes gzip members, checks the complete JSON values, and
replaces an asset with a same-length file and a new compressed sibling
while the HTTP/2 connection stays open.
The WebSocket checks include a handshake and first frame in one write,
fragmented text, binary messages, control frames and invalid encodings.
The gRPC checks cover the shared port, TLS, fragmented requests,
signed arithmetic, malformed envelopes and final trailers after
flow-control stalls.

```sh
"$work/output/macos-arm64/tests" "--test-filter=MODULE(RUNTIME)::unwind_"
for module in std compress crypto http grpc protobuf json quic tls xml; do
  "$work/output/macos-arm64/tests" "--test-filter=MODULE($module)::" || exit 1
done
"$work/verify" -server "$server" -dataset "$work/dataset.json"
```

The verifier checks the QUIC close codes for transport, HTTP/3 and
QPACK errors. It also sends a second request on a connection after
the server resets a malformed request stream.

The optional `-arena-streams` flag adds a correctness run with 256 HTTP/2
connections carrying 100 streams each and 64 HTTP/3 connections carrying
64 streams each. The client varies both query parameters to detect
misrouted responses. Each connection issues a complete window before reading
its results. The QUIC client processes acknowledgements independently on
each connection. It probes with unacknowledged data in new packets after
an idle interval and reports the probe count.
The process needs enough file descriptors for the simultaneous connections.

## HTTP Arena measurements

`benchmark.sh` runs one profile and connection count against a listening
server on the default ports. It sources the profile definitions, client
arguments, execution functions and output parsers from a local
[HTTP Arena checkout](https://github.com/http-arena/HttpArena/tree/e5ffc442920685d9087cb2b9f22efcfcd7c54629).
The Linux load generator needs Bash 4 or later, Python 3, taskset, curl
with support for the selected protocol, and the native client listed below.
The compressed JSON and static file checks use curl with gzip and Brotli
decoding. The JSON check requires curl 7.84 or later. The HTTP/2 profiles
require h2load 1.69.0 or later. The HTTP/3 profiles use the Arena
build of h2load with QUIC support.
The WebSocket profiles use the upstream Python validator and gcannon
with WebSocket support. The gRPC profiles use curl and `cmp` to check
the HTTP/2 response, exact sum and gRPC status before timing with h2load.
`H2LOAD_H3` specifies the path to that executable. On hosts where
`localhost` selects IPv6, `H2LOAD_H3_CMD="h2load --connect-to=127.0.0.1:8443"`
directs the QUIC client to the IPv4 listener and preserves the URI authority.
The JSON over TLS profile uses wrk with HTTP Arena's Lua script.
The fixed-rate profiles read the server's cgroup v2 `cpu.stat` file
through `SERVER_CPU_STAT`. The client must run in a separate cgroup.
The two latency profiles and `8gbit` use zrk. The connection ramp uses
gcannon 0.12.0 or later and reads the adjacent `memory.current` file.

The `uneven-con` profile uses gcannon 0.13.2 or later. It reads
`SERVER_CPU_STAT` and the adjacent `cpuset.cpus.effective` file to
measure CPU time and identify the server's CPUs. Both windows use the
same connections. The client first issues requests on every connection,
then sends requests on 1,024 connections spread over two server CPUs.
The other connections stay open during the second window.

The `json` profile runs the upstream validator and requires gcannon
0.15.0 or later. The client needs a writable `requests/json` directory
for the verified corpus. The upstream checker samples responses while
the load runs.

The following example assumes a server on CPUs 0–3, a client on CPUs
4–13 and a certificate generated by the verifier. Each invocation uses
a freshly started server. The benchmark and server share a loopback
network. The environment variable `CURL_CA_BUNDLE` identifies the
certificate for the HTTPS checks.

```sh
upstream=/path/to/HttpArena
export CURL_CA_BUNDLE="$PWD/$work/localhost/server.crt"
export GCANNON_CPUS=4-13
bash "$arena/benchmark.sh" "$upstream" baseline-h2 256
```

The following examples use a server in the `http-server` cgroup. Each
command starts a separate measurement against a fresh server.

```sh
export SERVER_CPU_STAT=/sys/fs/cgroup/http-server/cpu.stat
bash "$arena/benchmark.sh" "$upstream" 8gbit 512
bash "$arena/benchmark.sh" "$upstream" connections-1m 1000000
```

The `8gbit` profile checks HTTP/1.1 over TLS 1.3 with an empty body and
random binary bodies of 1 byte, 1 KiB, 10 KiB and 100 KiB. It repeats
the 10 KiB and 100 KiB checks with chunked transfer encoding and compares
each response byte for byte. The timed requests carry 10 KiB in each
direction. At 50,000 successful requests per second the two directions
carry 8.192 Gbit/s of application data in total.

The `connections-1m` profile requires the `public` listener in an
isolated network, a file descriptor limit of at least 1,004,096 on each
side and sufficient memory for both processes and their sockets.
`FRAMEWORK_MEM_LIMIT` specifies the server container's memory limit for
the upstream capacity check. The driver sends two different sums on the
same socket four seconds apart on each address from `127.0.0.1` through
`127.0.0.32`. The measured ramp starts at 1,024 connections and adds
100,000 at each step up to one million. The selected window reports the
number of connections held, request rate, server CPU time, memory use
and latency at the last successful step.

| Profile | Connection counts | Concurrent requests per connection | Client |
| --- | --- | --- | --- |
| `baseline-h2` | 256, 1024 | 100 | h2load with TLS and ALPN |
| `baseline-h2c` | 256, 1024, 4096 | 100 | h2load with prior knowledge |
| `json-h2c` | 1024, 4096 | 32 | h2load with the seven upstream URIs |
| `static-h2` | 256, 1024 | 32 | h2load with TLS and the 20 upstream URIs |
| `baseline-h3` | 64 | 64 | h2load-h3 with QUIC and ALPN |
| `static-h3` | 64 | 64 | h2load-h3 with the 20 upstream URIs |
| `unary-grpc` | 256, 1024 | 100 | h2load with a binary SumRequest on port 8080 |
| `unary-grpc-tls` | 256, 1024 | 100 | h2load with a binary SumRequest over TLS |
| `echo-ws` | 512, 4096, 16384 | 1 | gcannon with one outstanding message |
| `echo-ws-pipeline` | 512, 4096, 16384 | 16 | gcannon with pipelined messages |
| `echo-ws-limited` | 512, 4096 | 1 | gcannon with ten messages per connection |
| `baseline` | 4096 | 1 | gcannon with mixed HTTP/1.1 requests |
| `limited-conn` | 4096 | 1 | gcannon with ten requests per connection |
| `async` | 32000 | 1 | gcannon with 10 ms delays |
| `uneven-con` | 64000 | 1 | gcannon with two ten-second windows |
| `connections-1m` | 1000000 | 1 | gcannon with a connection ramp and one request per connection every four seconds |
| `json` | 4096 | 1 | gcannon with 4,096 generated JSON documents and 25 requests per connection |
| `json-tls` | 4096 | 1 | wrk with the seven upstream URIs |
| `static-tls` | 1024 | 1 | wrk with the 20 upstream file paths |
| `json-comp` | 4096, 16384 | 1 | gcannon with three item counts and 25 requests per connection |
| `latency-10k` | 1024 | 1 | zrk at 10,000 requests per second |
| `latency-1m` | 1024 | 1 | zrk at 1,000,000 requests per second |
| `8gbit` | 512 | 1 | zrk at 50,000 TLS echoes per second with 10 KiB bodies |

The HTTP/2 baseline profiles check the protocol, status, media type and
computed sums with fixed and randomized parameters before timing.
The HTTP/3 profiles check four responses on one QUIC connection.
The timed workload requests `/baseline2?a=1&b=1`. With the linked
revision's defaults, the client uses 64 threads and opens new connections
for each of three runs. The two latency profiles run for 20 seconds.
The delay profile runs for ten seconds. The JSON POST profile uses
one discarded warm-up and 15 seconds per run. The connection ramp
runs once and repeats the final step for three measurement windows.
The other profiles run for five seconds. The CPU cooldown lasts 30 seconds
before the test and 15 seconds between runs. The script reports the
highest valid throughput. The upstream `latency_score.py` selects a
fixed-rate run from its CPU cost, response rate and latency measurements.
The upstream h2load parser divides
successful responses by reported elapsed time and rejects incomplete or
unsuccessful results. For HTTP throughput profiles, the gcannon parser
counts 2xx responses per second. The script reports other status codes
and retains the measured rate for successful responses. For WebSocket
profiles, gcannon counts received frames. The script rejects socket and
HTTP errors reported by wrk because its rate includes failed responses.

The local driver leaves server startup, CPU allocation and host tuning
to the operator. The [upstream system settings](https://github.com/http-arena/HttpArena/blob/e5ffc442920685d9087cb2b9f22efcfcd7c54629/scripts/lib/system.sh)
include an MTU of 1,500 on the loopback interface. The server and client CPU sets, architecture, client
versions and run settings are part of the measurement. The full HTTP
Arena validation and leaderboard runs use the upstream infrastructure.

## Local load measurements

`load.go` is an independent Go standard library client. The following
commands build an ARM64 Linux client on the host, then show invocations
for a Linux environment where the server is listening on the default
ports. The client and the server each need a descriptor limit that
accommodates the selected connection count.

```sh
GOCACHE="$PWD/$work/go-cache" GOTOOLCHAIN=local GOOS=linux GOARCH=arm64 CGO_ENABLED=0 \
  go build -trimpath -o "$work/load" "$arena/load.go"
"$work/load" -connections 4096 -profile baseline
"$work/load" -connections 4096 -profile baseline -pipeline 16
"$work/load" -connections 4096 -profile json-tls -address 127.0.0.1:8081 \
  -ca "$work/localhost/server.crt" -dataset "$work/dataset.json"
```

The baseline rotates GET, fixed-length POST and chunked POST requests.
The JSON profile rotates the seven count and multiplier pairs from the
workload. `-profile json` runs the same JSON workload in cleartext.
The TLS client verifies the certificate for `localhost`.

Connection setup permits 64 simultaneous connection attempts. The client
reports setup time separately. By default it warms up for one second and
runs three five-second samples on the same connections. The elapsed time
includes completion of the last outstanding response in each sample.
Each client checks the status, content type, length and exact response
bytes, including independently serialized JSON. Any mismatch fails the run.
Latency percentiles use a histogram with 16 subdivisions per power of two
in microseconds. They measure a complete batch at pipeline depths above
one. The per-connection batch counts describe the distribution of work.
