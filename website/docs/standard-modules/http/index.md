# Module `http`

The `http` module serves HTTP/1.1, HTTP/2 and HTTP/3 requests with a
common handler interface. [TCP sockets](../net/index.md) and
[TLS streams](../tls/index.md) provide the byte streams for HTTP/1.1
and HTTP/2. HTTP/3 uses [QUIC](../quic/index.md) over UDP.

!!! warning "Experimental transport"
    The transport and its cryptographic implementation are experimental/unvalidated.

## Module dependencies

Request views, response bodies, field codecs and routing use the
[byte streams](../io/byte-streams.md) in `io`. In-memory messages use
`http`, `uri`, `io` and `std` alongside the runtime bindings.
`json_body()` and `send(@json value)` use `json`.
TCP serving requires `net`, secure sessions
use `tls`, and HTTP/3 uses `quic`. The WebSocket handshake uses `base64`
and `crypto`.

## TCP listeners

```quxlang
::version ENUM [http1_1 DEFAULT, http2, http3];
::serve FUNCTION(@listener net::tcp_listener_ref, @handler CONST& AUTO,
  @identity CONST->tls::server_identity DEFAULT(NULL), @limits:bounds limits DEFAULT(limits()),
  @connections std::optional#SZ DEFAULT(NULL), @pool CONST->io::runtime_pool DEFAULT(NULL),
  @version:protocol version DEFAULT(version::http1_1), @accept_http2 BOOL DEFAULT(FALSE),
  @operations MUT->io::operation_group DEFAULT(NULL)) ASYNC
::serve FUNCTION(@listeners CONST& net::tcp_listener_group, @pool CONST& io::runtime_pool,
  @handler CONST& AUTO, @identity CONST->tls::server_identity DEFAULT(NULL), @limits:bounds limits DEFAULT(limits()),
  @connections_per_queue std::optional#SZ DEFAULT(NULL), @version:protocol version DEFAULT(version::http1_1),
  @accept_http2 BOOL DEFAULT(FALSE)) ASYNC
```

`serve` references a bound, listening socket and launches one coroutine per
accepted connection. Each coroutine owns its connected socket. The handler,
identity and optional [runtime pool](../io/runtime-services.md) must
outlive the listener operation and all its sessions. The pool distributes
successive connections across runtime partitions. Without a pool, each
session runs on the listener's runtime.

Omitting `connections` selects continuous acceptance. A supplied count
stops acceptance after that many connections and joins the outstanding
sessions. A count of zero returns immediately.

The [listener group](../net/tcp-listener.md#tcp-listener-groups) overload
starts an accept loop for each listening queue. The pool assigns the loops
to runtime partitions in order. With multiple queues, each session runs
on the runtime that accepted it. With a single queue, the pool distributes
successive sessions across partitions. `connections_per_queue` bounds each
loop independently. Normal completion requires each queue to reach its
count and all sessions to finish. The group and pool must outlive the call.

The queues share an [operation group](../io/async-runtime.md#coordinated-failure).
A failure to start or run an accept loop interrupts the other accepts
and requests shutdown of connected sessions. The server joins the loops
and sessions and propagates the first failure. A single listener can
participate in a caller-owned group through `@operations`. This group
must outlive the call. A handler performing independent work must finish
that work before the join can complete.

A non-null `identity` enables TLS 1.3. The version selects the application
protocol for that listener. HTTP/1.1 over TLS accepts clients without ALPN.
HTTP/2 over TLS requires `h2`. Cleartext HTTP/2 uses prior knowledge.
The plaintext HTTP/1.1 listener treats a TCP reset as the end of input.
An incomplete request body cannot satisfy a handler's request for more bytes.

An HTTP/1.1 listener with `@accept_http2 TRUE` recognizes the HTTP/2
connection preface on the same cleartext port. The server waits for a
complete match across reads and transfers any following bytes to the HTTP/2
parser. On a mismatch the HTTP/1.1 decoder sees all received bytes. This
mode requires a handler that accepts requests from both protocols.
`serve` throws `http::error::invalid_protocol` if this option accompanies a
TLS identity or a protocol other than HTTP/1.1. HTTP/3 uses `serve_http3`.

## Example

The program serves one HTTP/1.1 connection on the loopback interface and reads the response through a TCP client.

```quxlang
--8<-- "example-programs/reference-programs/http_loopback/main.qxs"
```

### Output

```text
--8<-- "example-programs/reference-programs/http_loopback/expected-output.txt"
```

## Routing and middleware

```quxlang
::lookup FUNCTION(@request CONST& http::routed_request, @response MUT& http::response)
{
  VAR id := request.path_unsigned("id");
  VAR page := request.query_unsigned(@name "page", @fallback 1 AS U64);
  response.send(@number id +? page);
}

::cache_policy FUNCTION(@request CONST& http::routed_request,
  @response MUT& http::response, @next AUTO)
{
  next(@request request, @response response);
  response.add_header(@name "Cache-Control", @value "no-store");
}

::serve_items FUNCTION(@listener net::tcp_listener_ref) ASYNC
{
  VAR endpoint := http::with_middleware(@middleware cache_policy, @handler lookup);
  VAR routes := http::router(@routes :[
    http::route#(@method "GET", @path "/items/{id}")(@handler endpoint)
  ]);
  http::serve(@listener listener, @handler routes);
}
```

`http::route` binds a handler to a method token and an absolute path
pattern at compile time. A parameter occupies a full segment between
slashes and has a unique, nonempty token name in braces. The parameter
matches one nonempty segment. The match preserves case, empty literal
segments and a trailing slash. The query is separate from the path.
GET also accepts HEAD. An explicit HEAD registration takes precedence
when it appears before the corresponding GET registration.
The pattern `"*"` is valid for OPTIONS and matches the server-wide
asterisk target literally.

`http::router(@routes registrations)` accepts a positional composite of
registrations and dispatches synchronously in declaration order.
`http::async_router` accepts the same arguments and can suspend on TCP
listeners. Both factories accept an optional `@fallback` handler with
a `handle` method. The first matching method and path select the handler.
If only the path matches, the router returns 405 with the matching
methods in `Allow`. An unknown path passes to the fallback or returns 404.
For an unknown path, an HTTP/1.1 session can invoke a synchronous fallback
directly in the connection coroutine. A matching path goes through method
selection even when its registered handler can suspend.
The registration stores each supplied callable. The receivers of bound
methods must outlive all calls through the router.

`http::routed_request` extends `request_view`. The method
`path_value(name)` returns the encoded segment. The method
`decode_path_value(@name name, @output writer)` appends the decoded
segment to a byte writer and preserves plus signs. Escaped separators
cannot alter the selected route. The method `path_unsigned(name)`
parses an unsigned decimal segment. A missing parameter or invalid
decimal value throws `http::error::bad_request`.

`http::with_middleware(@middleware filter, @handler action)` composes
synchronous callables. A filter receives `@request`, `@response` and
`@next`. It can finish the response directly, or invoke `next` once and
then amend the response. Nested filters run from the outermost to the
innermost before the handler and unwind in reverse order. A registration
can use the result as its route handler. An application filter takes
`http::request_view` and wraps a router's bound `handle` method. The
result can be passed directly to `http::serve`.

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
| `protocol` | The HTTP version that carried this request. |
| `method` | Case-sensitive HTTP method. |
| `target` | Request target including the optional query. |
| `path` | Encoded path or the asterisk target. An empty absolute URI path yields `/`. |
| `query` | Query bytes after the separator. |
| `headers` | Header field lines available to the handler. |
| `body` | Complete request body after transfer decoding. |
| `close` | Whether the HTTP/1.1 request asks to close the connection. |

The byte fields of `http::request_view` are [buffer views](../io/byte-streams.md#byte-storage).
The `authority()` method returns the authority used for routing. For
an absolute-form target, this is the URI authority. Other targets use
the Host field. The method raises `http::error::bad_request` if the
authority is absent. The `header("Host")` lookup reports the field
independently of an absolute URI.
A handler copies any values it retains beyond the invocation.

```quxlang
.header FUNCTION(@ARG:name io::buffer_const_ref) CONST: std::optional#io::buffer_const_ref
.query_value FUNCTION(@ARG:name io::buffer_const_ref) CONST: std::optional#io::buffer_const_ref
.encoding_preference FUNCTION(@ARG:coding io::buffer_const_ref) CONST: U16
```

`request.header(name)` returns the first case-insensitive field match
after trimming optional whitespace. `request.query_value(name)` returns
the first matching `name=value` pair's value. Query names are case-sensitive.
Both operations return an empty optional when the name is absent.
A present field with an empty value, including a query pair such as
`name=`, returns an engaged optional containing a zero-length range.
The path and query preserve the original percent encoding.

`request.header_fields()` returns an independent `http::header_reader`.
The cursor starts before the first field. The method
`read(@name name, @value value)` stores the next field name and its
trimmed value in two `io::buffer_const_ref` variables. It returns
`FALSE` at the end. The method `find(name)` advances through the next
case-insensitive match and returns its value as an optional view. A
failed search consumes the remaining fields. Repeated fields appear
in their original order. All views share the lifetime of the request.

`request.query_unsigned(@name name, @fallback value)` reads the first
matching decimal value as a `U64`. The optional fallback applies to a
missing pair. An absent required value, an empty value, a nondecimal
byte or overflow throws `http::error::bad_request`. The same decimal
rules apply to `request.body_unsigned()`.

`request.query_parameters()` and `request.form_body()` return an owned
`http::form` for the query or body. The parser splits fields at ampersands
and splits each field at its first equals sign before decoding. It
preserves repeated names and fields without an equals sign, skips empty
fields, converts plus signs to spaces and decodes hexadecimal percent
escapes. A malformed escape throws `bad_request`. The methods `size()`,
`name(index)` and `value(index)` expose the pairs in input order. The
index must be less than `size()`. The method `get(name)` returns an
optional view of the first matching value. All views refer to the form.

`request.json_body()` parses the body into an owning
[`json::document`](../json/index.md#jsondocument) and propagates its
parse errors. The handler chooses the parser according to the request
media type. The independent cursor from `request.body_reader()` reads the
buffered body with `io::byte_reader`.

`request.encoding_preference(coding)` reads all `Accept-Encoding` fields
in order. It returns the first explicit weight for the requested coding
in thousandths. A missing weight represents 1,000. A zero or malformed
weight excludes that coding. A wildcard supplies the weight for unlisted
codings. The server gives an implicit `identity` a fallback weight of one
unless a wildcard excludes it. Without a matching field, the weight of
any other coding is zero.

`http::response` starts with status `200`, the media type
`"text/plain"`, an empty [`body` writer](../io/byte-streams.md) and
`close` set to `FALSE`. The handler can set a final `status` from 200
through 599 and write the representation to `body`.

`set_content_type(value)` copies a media type into the response. An empty
value selects the default media type. `content_type()` returns a view of the current
value until the next update or reset. `add_header(@name name, @value value)`
copies an additional end-to-end field. Invalid names, unsafe values and
reserved framing fields throw `http::error::invalid_response`. The server
selects the framing and supplies the content length when applicable.
HEAD responses omit body bytes. Responses with status
204 or 304 omit the representation. `reset()` restores the defaults
and reuses allocated storage.

The HTTP servers supply a `Date` field in IMF-fixdate format on final
responses when the system clock supplies a representable UTC time.
The server samples the clock once for a batch of responses. An explicit
`Date` field takes precedence. A second explicit `Date` field raises
`http::error::invalid_response`. Standalone `response.encode` calls use
the fields supplied by the application.

### Response trailers

`response.add_trailer(@name name, @value value)` copies a field to the
trailing field section. HTTP/1.1 announces the field names in `Trailer` and
uses chunked transfer coding. HTTP/2 and HTTP/3 send a final field section
after the response data. Flow control can defer that section until the
server has sent the last body byte. [Unary gRPC](../grpc/index.md) uses
this operation for the completion status.

Trailers obey the field syntax and framing restrictions of `add_header`.
The server also rejects `Host`, `Date`, `Content-Encoding`, `Content-Range`,
`Authorization`, `Set-Cookie`, `Cache-Control` and `WWW-Authenticate` as
trailers. A handler that supplies a prohibited field receives
`http::error::invalid_response`. A response with status 204 or 304 cannot
carry trailers.

### Declaring a response

```quxlang
response.send(@status 201, @json value,
  % [http::response_header(@name "Location", @value "/items/12")]);
```

Each `send` overload replaces the status, media type and representation
in the current response. The status defaults to 200. The optional
positional list appends validated fields to any headers already set.
All input ranges must live through the call and be independent of
response storage. The server frames the result after the handler returns.

| Argument | Representation |
| --- | --- |
| `@body io::buffer_const_ref` | The method copies the bytes. The optional `@media_type` defaults to `text/plain`. |
| `@number U64` | The method formats an unsigned decimal integer as `text/plain`. |
| `@json value` | The method calls `value.serialize(@output writer)` and finishes one JSON value with media type `application/json`. |
| `@file CONST& io::file` | The method reads a regular file from the current position to the end into the response buffer. The optional `@media_type` defaults to `application/octet-stream`. The caller owns the file. |

### Static directories

```quxlang
VAR files http::static_directory :(@directory directory,
  @cache_bytes_per_partition 4194304, @partitions workers);
files.serve(@name filename, @request request, @response response);
```

`http::static_directory` is a rooted handler for a trusted, stable,
flat directory of regular files. The directory must exclude symbolic
links, hard links, devices and other special files. The constructor
copies the directory string. An empty directory name disables serving.
The method accepts one nonempty filename consisting of ASCII letters,
digits, underscores, hyphens and internal dots. It rejects reserved
device stems and names with leading or trailing dots.

The original file must exist. The method selects the original, its
`.br` sibling or its `.gz` sibling according to the request's encoding
preferences. Serving replaces the response body and its representation
metadata. The cache stores and charges only the selected file bytes,
including when the request selects a compressed representation. The
original extension determines the media type.
The response includes `Vary: Accept-Encoding`. A missing file or
invalid name yields 404. An unacceptable set of available representations
yields 406. A file access or transfer failure yields 500.

The optional `@partitions` count defaults to one. The optional
`@cache_bytes_per_partition` budget defaults to zero. A zero value for
either argument disables caching. Each partition charges the stored
content lengths, path lengths and representation records against its
budget. Allocator overhead and response buffers lie outside this budget.
The budget does not limit the size of a response. A worker reads from
disk when its partition is busy or file observation is unavailable.

Each partition checks its
[`io::directory_observation`](../io/filesystem.md#directory-observations)
before lookup. An event invalidates the partition, including any
records for absent compressed variants. The cache requires local
updates visible to the observation backend. File publishers must
keep the original and its encoded variants consistent.

### Response compression

`response.negotiate_gzip(@request request)` selects a representation after
the handler writes the unencoded body. The method adds
`Vary: Accept-Encoding`. When the request accepts gzip with a weight at
least as high as identity, the method encodes the body as one gzip
member with [`compress::write_gzip`](../compress/index.md#compresswrite_gzip)
and adds `Content-Encoding: gzip`. Otherwise, an acceptable identity
representation uses the existing body. If both codings are unacceptable,
the method sets status 406 and clears the body.

The handler calls this method once for an unencoded representation.
Compression can reveal information through the length of a response that
combines secrets with input controlled by the requester.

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

`headers` bounds request metadata. HTTP/1.1 counts the request line,
the field lines and their terminating CRLFs. An oversized request line
produces status 400. An oversized header section produces status 431.
HTTP/2 and HTTP/3 apply the limit to the decoded field section.
`body` limits decoded request bytes.
`chunk_metadata` bounds HTTP/1.1 chunk framing and trailers. HTTP/2
additionally limits simultaneous streams and the total queued body
bytes on a connection. The HTTP/2 and HTTP/3 servers omit optional
SETTINGS parameters for unrestricted resources. A configured field size
that exceeds the protocol's SETTINGS range applies locally.

## HTTP/1.1

```quxlang
::serve_connection FUNCTION(@stream MUT& AUTO(stream_type), @handler CONST& AUTO(handler_type),
  @limits:bounds limits DEFAULT(limits()), @batch_bytes SZ DEFAULT(16384), @accept_http2 BOOL DEFAULT(FALSE)) ASYNC
```

The stream supplies `read(@buffer destination)` and `write(@buffer source)`
operations that return byte counts. The server keeps the connection open
between requests, dispatches pipelined requests in order and batches
encoded responses. It flushes the batch before reading more input, closing
the connection or after reaching `batch_bytes`. A request framing error
produces a 4xx response. An invalid response or an unhandled application
exception produces a 500 response. Both failure paths close the connection.

### Streaming request bodies

```quxlang
::count_upload STRUCT
{
  .handle FUNCTION(@request CONST& http::request_view,
    @reader MUT& AUTO, @response MUT& http::response) ASYNC CONST
  {
    VAR storage [4096]BYTE;
    VAR buffer io::buffer_ref :(@data storage[&0], @size storage.SIZE());
    VAR total U64;
    LOOP DO {
      VAR received := reader.read(@buffer buffer);
      IF (received == 0) {
        BREAK;
      }
      total := total +? (received AS U64);
    }
    response.send(@number total);
  }
}
```

The HTTP/1.1 server selects a compatible `handle` overload with an
additional `@reader` argument before the buffered overload. The handler
starts after header validation. Its request view contains the headers,
target and method and has an empty `body`. The server keeps the header
views valid while it reuses the decoder's storage for payload bytes.

`http::request_body#stream_type.read(@buffer destination)` requires a
nonempty writable range. It returns a byte count and may return a
short fragment. Only zero means that the complete body has arrived.
The reader consumes transfer framing, validates trailers and applies the
same size limits as the buffered decoder. It leaves any pipelined request
in the connection buffer. Premature end of input throws
`http::error::bad_request`. An empty destination throws
`io::invalid_transfer_size`. The connection closes after the response
if the handler returns with incomplete framing or unread data.

HTTP/2 and HTTP/3 collect each stream's message before dispatch.
A compatible `@reader` overload on those protocols receives an
[`io::byte_reader`](../io/byte-streams.md#iobyte_reader) over the
assembled body. HTTP/3 handlers must be synchronous.

### Incremental decoder

The incremental `request_decoder(@limits bounds, @capacity initial_size)`
starts with 1,024 bytes by default. The decoder grows its storage as needed.
`input()` exposes writable storage and `commit(count)` records the received prefix. Each `parse()` call
returns one of three `parse_result` values.

| Result | Caller action |
| --- | --- |
| `need_input` | The caller receives more bytes into `input()` and commits the count. |
| `send_continue` | The caller sends `100 Continue` and calls `parse()` again. |
| `ready` | The caller consumes `current()` before advancing the decoder. |

The decoder accepts origin-form targets, absolute HTTP and HTTPS URIs
without user information and `OPTIONS *`. It checks a single Host field, field syntax,
body lengths and chunk framing. It rejects conflicting transfer lengths,
decodes chunked bodies in place and checks trailer syntax. The connection
server maps malformed requests, excessive bodies, unsupported expectations
and excessive metadata to 400, 413, 417 and 431 respectively.

### WebSocket sessions

An HTTP/1.1 GET handler can accept a WebSocket handshake and provide a
message handler. The following route echoes each complete message with
its original text or binary type.

```quxlang
::echo_message FUNCTION(@message CONST& http::websocket_message, @sender MUT& http::websocket_sender)
{
  sender.send(@kind message.kind, @payload message.payload);
}

::accept_echo FUNCTION(@request CONST& http::routed_request, @response MUT& http::response)
{
  response.upgrade_websocket(@request request.message, @handler echo_message<-);
}
```

`upgrade_websocket` requires a non-null `websocket_handler` and a GET request
with an empty body, an open connection, the WebSocket upgrade tokens, a
single Base64 key encoding 16 bytes, and a single version field. An invalid
handshake raises `http::error::bad_request`. An unsupported version produces
HTTP 426 with `Sec-WebSocket-Version: 13`. A successful handshake produces
HTTP 101 and transfers any bytes buffered after the request to the frame
parser.

The parser accepts masked client frames. It joins continuation frames
before invoking the handler, validates UTF-8 across read and fragment
boundaries, and applies `limits.body` to the complete message. Ping, pong
and close frames can occur between fragments. The server answers pings
and handles the closing handshake.

`websocket_message.kind` is `websocket_kind::text` or
`websocket_kind::binary`. The `payload` view and the sender are valid for
the duration of the callback. `sender.send` copies a complete message.
`sender.close(@code code, @reason reason)` queues a close frame. The
defaults are code 1000 and an empty reason. A reason can contain up to
123 UTF-8 bytes. Sending after close, using an invalid close code, or
exceeding the reason limit raises `http::error::invalid_response`.
Invalid outgoing text raises `io::invalid_unicode`.

The server uses code 1002 for a framing violation, 1007 for invalid
incoming text, 1009 for a message exceeding the body limit, and 1011 for
an uncaught message handler exception on an open session.

## HTTP/2

```quxlang
::serve_http2_connection FUNCTION(@stream MUT& AUTO, @handler CONST& AUTO(handler_type),
  @secure BOOL, @limits:bounds limits DEFAULT(limits()), @initial io::buffer_const_ref DEFAULT(io::buffer_const_ref())) ASYNC
```

`secure` selects the expected request scheme. `initial` supplies any
bytes already read from the start of the connection. The server processes
the connection preface, SETTINGS, HPACK field sections including
CONTINUATION frames, DATA and flow-control updates. It maintains
independent stream state and dispatches complete requests serially on
each connection. A retained response can send DATA when the stream and
connection windows both have credit. A SETTINGS reduction can make the
stream window negative. A subsequent WINDOW_UPDATE or SETTINGS change
can restore credit and resume the response at its saved offset. When a
peer initiates shutdown with GOAWAY, the server announces the last stream
it accepted. Pending requests can receive flow-control credit and finish
until the peer closes the transport.
The connection coroutine invokes the handler once per complete request.
Adjacent bodyless requests with identical, self-contained HEADERS blocks
can reuse the preceding decoded fields. The server checks stream state
on every request and invalidates the saved fields when a header block
changes the HPACK table or the connection processes a different request.
The decoder accepts dynamic entries and Huffman strings.

The response encoder can index the generated content type and length
when both entries fit in the peer's HPACK table. It applies table size
changes at the beginning of the next emitted header block. The handler
produces the response body on every invocation.

## HTTP/3

```quxlang
::serve_http3 FUNCTION(@socket net::udp_session_ref, @identity CONST& tls::server_identity,
  @handler CONST& AUTO(handler_type), @timers MUT& io::timer_queue,
  @limits:bounds limits DEFAULT(limits()), @transport quic::limits DEFAULT(quic::limits()),
  @maximum_connections SZ DEFAULT((0 AS SZ) #!!)) ASYNC

::serve_http3 FUNCTION(@sockets CONST& net::udp_session_group, @pool CONST& io::runtime_pool,
  @identity CONST& tls::server_identity, @handler CONST& AUTO, @timers MUT& io::timer_queue,
  @limits:bounds limits DEFAULT(limits()), @transport quic::limits DEFAULT(quic::limits()),
  @connections_per_queue SZ DEFAULT((0 AS SZ) #!!)) ASYNC
```

The single-socket overload applies `maximum_connections` to the dispatcher.
The [UDP session group](../net/udp-session.md#udp-session-groups) overload
starts one dispatcher per receive queue and assigns the queues to runtime
partitions in round-robin order. Each dispatcher owns its connection table
and applies `connections_per_queue` independently. The pool, sockets,
identity, handler and timer queue must outlive the server. The handler
can receive concurrent calls from different partitions. A dispatcher or
timer failure interrupts pending operations on sibling queues. The server
joins the dispatchers before propagating the first exception.

The server selects `h3` and uses the QUIC dispatcher. It handles the
control and QPACK streams and accepts static references and literals
with zero dynamic table capacity. The synchronous handler receives a
complete bidirectional request stream. QUIC renews receive credit while
the request arrives. Each receive queue reuses its request fields, body
and response buffers across streams. The request and response views
are valid during the handler call. Responses that exceed current flow-control credit
wait within the configured queue limit. The server registers a
[write notification](../quic/index.md#connection-and-stream-events) for
each blocked stream. A notification resumes the response at its last
queued byte offset or releases it if the peer stopped the stream.
The socket, identity, handler and timer queue must remain
alive until the server returns.

The peer must open at most one control stream and one stream for each
QPACK direction. Its control stream begins with SETTINGS.
The server accepts extension frames and
enforces the identifier ordering rules for GOAWAY and MAX_PUSH_ID.
The server sends no push promises.

A malformed request, such as a repeated pseudo-field or a content
length mismatch, causes a stream reset. Other requests on the
connection can complete. Invalid framing, invalid QPACK representations
and critical stream failures cause a QUIC application close with the
corresponding [HTTP/3](https://www.rfc-editor.org/rfc/rfc9114#section-8.1)
or [QPACK](https://www.rfc-editor.org/rfc/rfc9204#section-6) code.
