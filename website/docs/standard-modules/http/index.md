# Module `http`

The `http` module serves HTTP/1.1, HTTP/2 and HTTP/3 requests with a
common handler interface. [TCP sockets](../net/index.md) and
[TLS streams](../tls/index.md) provide the byte streams for HTTP/1.1
and HTTP/2. HTTP/3 uses [QUIC](../quic/index.md) over UDP.

!!! warning "Experimental transport"
    The transport and its cryptographic implementation are experimental/unvalidated.

## TCP listeners

```quxlang
::version ENUM [http1_1 DEFAULT, http2];
::serve FUNCTION(@listener net::tcp_listener_ref, @handler CONST& AUTO,
  @identity CONST->tls::server_identity DEFAULT(NULL), @limits:bounds limits DEFAULT(limits()),
  @connections std::optional#SZ DEFAULT(NULL), @pool CONST->io::runtime_pool DEFAULT(NULL),
  @version:protocol version DEFAULT(version::http1_1)) ASYNC
```

`serve` borrows a bound, listening socket and launches one coroutine per
accepted connection. Each coroutine owns its connected socket. The handler,
identity and optional [runtime pool](../io/runtime-services.md) must
outlive the listener operation and all its sessions. The pool distributes
successive connections across runtime partitions. Without a pool, each
session runs on the listener's runtime.

Omitting `connections` selects continuous acceptance. A supplied count
stops acceptance after that many connections and joins the outstanding
sessions. A count of zero returns immediately.
A non-null `identity` enables TLS 1.3. The version selects the application
protocol for that listener. HTTP/1.1 over TLS accepts clients without ALPN.
HTTP/2 over TLS requires `h2`. Cleartext HTTP/2 uses prior knowledge.

## Example

The program serves one HTTP/1.1 connection on the loopback interface and reads the response through a TCP client.

```quxlang
--8<-- "example-programs/reference-programs/http_loopback/main.qxs"
```

### Output

```text
--8<-- "example-programs/reference-programs/http_loopback/expected-output.txt"
```

## Handler contract

```quxlang
.handle FUNCTION(@request CONST& http::request_view, @response MUT& http::response) CONST
```

The handler is shared across connections. The TCP servers also accept
an asynchronous `handle` method. A handler that writes shared state must
synchronize access to it. Each request and response belongs to one
invocation.

| Request field | Meaning |
| --- | --- |
| `method` | Case-sensitive HTTP method. |
| `target` | Origin-form request target including the optional query. |
| `path` | Path before the query separator. |
| `query` | Query bytes after the separator. |
| `headers` | Header field lines available to the handler. |
| `body` | Complete request body after transfer decoding. |
| `close` | Whether the HTTP/1.1 request asks to close the connection. |

The byte fields of `http::request_view` are borrowed [buffer views](../io/buffer-ref.md).
A handler copies any values it retains beyond the invocation.

```quxlang
.header FUNCTION(@ARG:name io::buffer_const_ref) CONST: std::optional#io::buffer_const_ref
.query_value FUNCTION(@ARG:name io::buffer_const_ref) CONST: std::optional#io::buffer_const_ref
```

`request.header(name)` returns the first case-insensitive field match
after trimming optional whitespace. `request.query_value(name)` returns
the first matching `name=value` pair's value. Query names are case-sensitive.
Both operations return an empty optional when the name is absent.
A present field with an empty value, including a query pair such as
`name=`, returns an engaged optional containing a zero-length range.
The path and query preserve the original percent encoding.

`http::response` starts with status `200`, the media type
`"text/plain"`, an empty [`body` writer](../io/byte-streams.md) and
`close` set to `FALSE`. The handler can set a final `status` from 200
through 599 and write the representation to `body`.

`set_content_type(value)` copies a media type into the response. An empty
value selects the default media type. `content_type()` borrows the current
value until the next update or reset. `add_header(@name name, @value value)`
copies an additional end-to-end field. Invalid names, unsafe values and
reserved framing fields throw `http::error::invalid_response`. The server supplies the
content length. HEAD responses omit body bytes. Responses with status
204 or 304 omit the representation. `reset()` restores the defaults
and reuses allocated storage.

## Resource limits

```quxlang
::limits STRUCT
.CONSTRUCTOR FUNCTION(@headers SZ DEFAULT((0 AS SZ) #!!), @body SZ DEFAULT((0 AS SZ) #!!),
  @chunk_metadata SZ DEFAULT((0 AS SZ) #!!), @concurrent_streams U32 DEFAULT((0 AS U32) #!!),
  @buffered_bodies SZ DEFAULT((0 AS SZ) #!!))
```

Each default is the largest representable value of its type. Applications
can restrict individual resources. For example, `http::limits(@body 0)`
accepts only requests with an empty body. The decoder grows storage as
bytes arrive. A declared body length alone does not allocate a body buffer.

`headers` bounds request metadata. `body` limits decoded request bytes.
`chunk_metadata` bounds HTTP/1.1 chunk framing and trailers. HTTP/2
additionally limits simultaneous streams and the total queued body
bytes on a connection. The HTTP/2 and HTTP/3 servers omit optional
SETTINGS parameters for unrestricted resources. A configured field size
that exceeds the protocol's SETTINGS range applies locally.

## HTTP/1.1

```quxlang
::serve_connection FUNCTION(@stream MUT& AUTO, @handler CONST& AUTO,
  @limits:bounds limits DEFAULT(limits()), @batch_bytes SZ DEFAULT(16384)) ASYNC
```

The stream supplies `read(@buffer destination)` and `write(@buffer source)`
operations that return byte counts. The server keeps the connection open
between requests, dispatches pipelined requests in order and batches
encoded responses. It flushes the batch before reading more input, closing
the connection or after reaching `batch_bytes`. A handler exception
produces a 500 response and closes the connection.

The incremental `request_decoder(@limits bounds, @capacity initial_size)`
starts with 2,048 bytes by default. `input()` exposes writable storage
and `commit(count)` records the received prefix. Each `parse()` call
returns one of three `parse_result` values.

| Result | Caller action |
| --- | --- |
| `need_input` | The caller receives more bytes into `input()` and commits the count. |
| `send_continue` | The caller sends `100 Continue` and calls `parse()` again. |
| `ready` | The caller consumes `current()` before advancing the decoder. |

The decoder checks origin-form targets, a single Host field, field syntax,
body lengths and chunk framing. It rejects conflicting transfer lengths,
decodes chunked bodies in place and checks trailer syntax. The connection
server maps malformed requests, excessive bodies, unsupported expectations
and excessive metadata to 400, 413, 417 and 431 respectively.

## HTTP/2

```quxlang
::serve_http2_connection FUNCTION(@stream MUT& AUTO, @handler CONST& AUTO,
  @secure BOOL, @limits:bounds limits DEFAULT(limits())) ASYNC
```

`secure` selects the expected request scheme. The server processes
the connection preface, SETTINGS, HPACK field sections including
CONTINUATION frames, DATA and flow-control updates. It maintains
independent stream state and dispatches complete requests serially on
each connection. A retained response can send DATA when the stream and
connection windows both have credit. A SETTINGS reduction can make the
stream window negative. A subsequent WINDOW_UPDATE or SETTINGS change
can restore credit and resume the response at its saved offset.
The encoder uses static field references and literals. The decoder
also accepts dynamic entries and Huffman strings.

## HTTP/3

```quxlang
::serve_http3 FUNCTION(@socket net::udp_session_ref, @identity CONST& tls::server_identity,
  @handler CONST& AUTO(handler_type), @timers MUT& io::timer_queue,
  @limits:bounds limits DEFAULT(limits()), @transport quic::limits DEFAULT(quic::limits()),
  @maximum_connections SZ DEFAULT((0 AS SZ) #!!)) ASYNC
```

The server selects `h3` and uses the QUIC dispatcher. It handles the
control and QPACK streams and accepts static references and literals
with zero dynamic table capacity. The synchronous handler receives a
complete bidirectional request stream. QUIC renews receive credit while
the request arrives. Responses that exceed current flow-control credit
wait within the configured queue limit. The server registers a
[write notification](../quic/index.md#connection-and-stream-events) for
each blocked stream. A notification resumes the response at its last
queued byte offset or releases it if the peer stopped the stream.
The socket, identity, handler and timer queue must remain
alive until the server returns.
