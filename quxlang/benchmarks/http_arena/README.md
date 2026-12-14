# Quxlang HTTP Arena server

The program runs coroutine listeners for HTTP/1.1, HTTP/2 and HTTP/3.
The server implements the HTTP Arena [baseline](https://http-arena.com/docs/test-profiles/h1/baseline/implementation/),
[JSON over TLS](https://http-arena.com/docs/test-profiles/h1/json-tls/implementation/),
[HTTP/2 baseline](https://http-arena.com/docs/test-profiles/h2/baseline-h2/implementation/)
and [HTTP/3 baseline](https://http-arena.com/docs/test-profiles/h3/baseline-h3/implementation/)
request shapes. The implementation uses the Quxlang standard modules and
operating system interfaces. The client tools run as separate processes.

**Security and scope.** The Quxlang crypto, TLS and QUIC code is experimental
and has no independent security audit. The listener defaults to loopback.
The server buffers complete messages. The benchmark uses the library defaults
for request sizes and idle connections. An isolated network confines access
to the load generators when the listener binds to all interfaces.
The local measurements exercise selected workloads. The HTTP Arena
Standard category specifies a standard TLS stack for JSON over TLS.
The custom TLS implementation needs a separate eligibility assessment.

## Release build

The following commands run at the repository root with a Release `qxc`
compiler on the host. The build script requires Python 3.10 or later.
Each `--target` adds one platform and architecture to the same compiler
invocation. The server uses the default instruction steppings.

```sh
arena=quxlang/benchmarks/http_arena
work=tmp/http_arena
python3 "$arena/build.py" --qxc misc/build/buildspaces/system-clang/quxlang/Release/qxc \
  --target macos:ARM64 --target linux:ARM64 --target linux:x64 --target windows:x64 \
  --tests --out "$work"
```

The compiler writes `server` and the optional `tests` executable under
`$work/output/<platform>-<cpu>`. Directory names use lowercase letters.
The test executables cover `std`, `io`, `net` and the six protocol and
data modules. Linux outputs run in a matching Linux environment.

## Local inputs

The server reads the [50-item dataset](https://raw.githubusercontent.com/MDA2AV/HttpArena/main/data/dataset.json)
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
server certificate.pem private-key.pem dataset.json [http-port https-port h2c-port h2-h3-port workers partitions [public]]
```

| Default port | Transport | Protocol |
| --- | --- | --- |
| 8080 | TCP | HTTP/1.1 |
| 8081 | TCP with TLS 1.3 | HTTP/1.1 |
| 8082 | TCP | HTTP/2 with prior knowledge |
| 8443 | TCP with TLS 1.3 | HTTP/2 with ALPN `h2` |
| 8443 | UDP with QUIC v1 | HTTP/3 with ALPN `h3` |

Port zero lets the operating system choose a port for each socket. The
`Listening` line gives the bound ports in the order above. The optional
final argument `public` selects all IPv4 interfaces. The server otherwise
binds to `127.0.0.1`.

The worker count defaults to the native thread count. Each worker has
its own runtime partition by default. The partition count may range from
one through the worker count. Accepted TCP connections rotate across
partitions. Each connection's coroutine owns its socket and reuses its
parser and output storage. The UDP listener uses a QUIC dispatcher and
a shared timer queue.

The server requests cooperative completion handling on Linux kernels
that support it. Its event loops enter the kernel during submission and
before waiting. A handler that runs indefinitely without entering the
kernel can delay that thread's completions. The runtime batches operations
during sustained I/O and flushes each partial batch before waiting.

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
| `POST /echo` | The request body as `application/octet-stream`. |

The JSON handler computes the derived field and serializes the typed items
for each request. The JSON writer escapes the fixed member names at compile
time. The count ranges from one through the number of records.
Omitting `m` selects a multiplier of one. An empty `m=` returns status
400. Numeric inputs are unsigned decimal integers with checked arithmetic.

## Interoperability checks

The verifier generates a temporary identity and launches a server on
ephemeral loopback ports. It checks response contents, pipeline ordering,
fragmentation, binary bodies, malformed messages, TLS authentication,
HTTP/2 stream multiplexing and HTTP/3 packet recovery. It sends a
64 KiB header field and an HTTP/1.1 body larger than 8 MiB. The TLS client
checks binary echoes around 64-, 256- and 512-byte record boundaries. An HTTP/2
test completes 513 concurrent requests in reverse order and releases
their responses with a flow-control update. Another test reduces the
window of a partially written response and resets a second stream.
The QUIC tests overlap two fragmented handshakes with the same original
destination ID on distinct paths while a third client closes its socket
before receiving a response. The HTTP/3 client releases 32 blocked responses in reverse order
by granting credit to one stream at a time. An upload requires multiple
stream and connection credit updates. A 2 MiB binary echo checks the complete
response across several thousand datagrams. The TLS client also checks server identities with
2048-, 2053-, 3072-, 4096- and 4097-bit RSA keys.

```sh
for module in std crypto http json quic tls xml; do
  "$work/output/macos-arm64/tests" "--test-filter=MODULE($module)::" || exit 1
done
"$work/verify" -server "$server" -dataset "$work/dataset.json"
```

The optional `-arena-streams` flag adds a correctness run with 256 HTTP/2
connections carrying 100 streams each and 64 HTTP/3 connections carrying
64 streams each. The client varies both query parameters to detect
misrouted responses. Each connection issues a complete window before reading
its results. The QUIC client processes acknowledgements independently on
each connection. It probes with unacknowledged data in new packets after
an idle interval and reports the probe count.
The process needs enough file descriptors for the simultaneous connections.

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
