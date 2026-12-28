# Module `grpc`

The `grpc` module adapts an [HTTP/2 request](../http/index.md) to a unary
Protocol Buffers handler. A successful call consumes one uncompressed
message, writes one uncompressed reply and ends the stream with a
`grpc-status` trailer.

## Unary service

```quxlang
IMPORT grpc;
IMPORT http;
IMPORT io;

::echo_message FUNCTION(@input io::buffer_const_ref, @output MUT& io::byte_writer)
{
  output.write(input);
}

::echo_call FUNCTION(@request CONST& http::routed_request, @response MUT& http::response)
{
  grpc::unary(@request request.message, @response response, @handler echo_message);
}
```

The application registers `echo_call` on the service's `POST` route. A method
named `Echo` in service `example.Messages` uses the path
`/example.Messages/Echo`. The handler receives the message bytes without
the five-byte envelope. It appends its reply to the supplied writer.
The input is valid for the duration of the call. A handler that interprets
fields can use the [`protobuf` module](../protobuf/index.md).

The envelope and message operations use [in-memory byte streams](../io/byte-streams.md). A running server also requires the HTTP/2 transport.

## Request and response contract

```quxlang
::unary FUNCTION(@request CONST& http::request_view, @response MUT& http::response, @handler AUTO)
```

The method requires HTTP/2, `POST`, and a `te` field containing `trailers`.
A violation produces HTTP 400. The supported media types are
`application/grpc` and `application/grpc+proto`. A missing or unsupported
media type produces HTTP 415.

The envelope consists of a one-byte compression flag and a four-byte
big-endian length. The length must equal the number of message bytes that
follow. An empty message has a five-byte envelope with all bytes set to
zero.

After HTTP validation, the response replaces any existing body. The new
envelope starts at byte zero. The response uses HTTP 200 and
`content-type: application/grpc`. The trailer carries the numeric value of
`grpc::status`. An error discards any partial reply.

| Condition | Completion status |
| --- | --- |
| The handler returns normally. | `ok` (0) |
| The envelope is malformed or the handler throws `protobuf::invalid_encoding`. | `invalid_argument` (3) |
| The reply exceeds the 32-bit message length. | `resource_exhausted` (8) |
| The request sets the compression flag to one. | `unimplemented` (12) |
| The handler throws a nonzero `grpc::status`. | The supplied status |
| The handler throws `ok` or another exception. | `internal` (13) |

The interface supports unary calls with the identity encoding. Streaming
RPCs, message compression and generated service bindings are outside this
interface.
