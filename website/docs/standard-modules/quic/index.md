# Module `quic`

The `quic` module implements a [QUIC version 1](https://www.rfc-editor.org/rfc/rfc9000)
server. The transport processes UDP datagrams, runs the
[TLS handshake](../tls/index.md#handshake-messages) over CRYPTO frames
and delivers ordered bytes on independent streams.
[HTTP/3](../http/index.md#http3) uses this transport.

!!! warning "Experimental transport"
    The transport and its cryptographic implementation are experimental/unvalidated.

## UDP server

```quxlang
::serve FUNCTION(@socket net::udp_session_ref, @identity CONST& tls::server_identity,
  @protocol io::buffer_const_ref, @handler CONST& AUTO(handler_type),
  @timers MUT& io::timer_queue, @limits:bounds limits DEFAULT(limits()),
  @maximum_connections SZ DEFAULT((0 AS SZ) #!!),
  @operations MUT->io::operation_group DEFAULT(NULL)) ASYNC
```

The server uses a bound UDP socket, an identity, an ALPN name, a handler
and a [timer queue](../io/runtime-services.md#iotimer_queue). Their owners
keep them alive for the duration of the call. A receive coroutine and a
timer coroutine advance the connections. The timer schedules work at
10 millisecond intervals, including during gaps in incoming traffic.
A binary heap holds at most one deadline per peer. Checking the earliest
deadline takes constant time. Scheduling, changing or removing a deadline
takes logarithmic time. A send in progress defers additional transmission
requests to the active sender, which processes them before releasing the
send direction.
The dispatcher accepts connections up to the caller's `maximum_connections`.
The default admits the full `SZ` range.

The UDP socket can report a destination failure during a later receive.
The server resumes receiving after `net::error::connection_reset`,
`net::error::connection_refused`, `net::error::network_unreachable` or
`net::error::message_too_large`.
These indications carry no authenticated connection ID. Other receive
failures propagate to the caller. A failure in the receive or timer
coroutine stops its sibling and interrupts pending socket operations.
The server joins the timer task and rethrows the first exception.
The optional [operation group](../io/async-runtime.md#coordinated-failure)
extends this behavior across dispatchers and must outlive each call.

Each server-issued connection ID identifies one peer on its original
path. During a handshake, the client's destination ID and the source
endpoint also route Initial packets. The first authenticated Handshake
packet retires this additional entry. Each lookup takes logarithmic time
in the number of active connections.

The handler declares a default-constructible `connection_state` for each
peer. Its synchronous `handle(@connection connection, @state state,
@opened opened)` method receives mutable references to a `server_connection`
and the corresponding state. `opened` is true on the first call after the
client Finished passes verification. The handler drains available stream
events and queues outgoing bytes before returning. The dispatcher removes the peer from the deadline queue and releases its
lock during the handler call. The timer can process other peers while
the handler has exclusive access to the current connection.

## Limits

```quxlang
::limits STRUCT
.CONSTRUCTOR FUNCTION(@connection_bytes SZ DEFAULT(1048576), @stream_bytes SZ DEFAULT(65536),
  @bidirectional_streams SZ DEFAULT(128), @unidirectional_streams SZ DEFAULT(8),
  @idle_timeout U64 DEFAULT(0), @client_hello_bytes SZ DEFAULT(tls::largest_client_hello),
  @queued_bytes SZ DEFAULT((0 AS SZ) #!!))
```

The byte and stream counts specify receive windows. The server advertises
these values as initial credit. Calls to `read_stream` return byte credit
on the connection and individual streams. Retiring a client stream returns
concurrency credit once the peer acknowledges its final writes. The server
combines updates to reduce control traffic. A stream can span successive
windows. The connection retains received prefixes until the stream retires.

`idle_timeout` uses milliseconds. Zero omits the local timeout. The
connection uses the smaller nonzero offer, with a minimum of three probe
timeouts. Idle expiration is disabled when both offers are zero.
[RFC 9000 section 10.1](https://www.rfc-editor.org/rfc/rfc9000#section-10.1)
defines the idle timer.

`client_hello_bytes` can restrict the initial TLS message below its
[wire format maximum](../tls/index.md#tcp-stream). `queued_bytes` bounds
the local delivery queue and defaults to the full `SZ` range.
Windows beyond the protocol range throw `quic::error::invalid_state`.

## Connection and stream events

```quxlang
::server_connection STRUCT
.CONSTRUCTOR FUNCTION(@destination io::buffer_const_ref, @source io::buffer_const_ref,
  @limits:bounds limits DEFAULT(limits()), @now U64 DEFAULT(0))
.receive FUNCTION(@datagram io::buffer_ref, @identity CONST& tls::server_identity,
  @protocol io::buffer_const_ref, @now U64) MUT: BOOL
.transmit FUNCTION(@output MUT& io::byte_writer, @now U64) MUT: BOOL
.read_stream FUNCTION(@ARG:result MUT& stream_event_view) MUT: BOOL
.request_write FUNCTION(@ARG:id U64) MUT
.next_writable FUNCTION() MUT: std::optional#U64
.write_stream FUNCTION(@id U64, @data io::buffer_const_ref, @fin BOOL DEFAULT(FALSE)) MUT: BOOL
.close FUNCTION(@code U64 DEFAULT(0), @reason io::buffer_const_ref DEFAULT(io::buffer_const_ref())) MUT
```

The constructor copies the destination and source connection IDs of the
first client Initial. `local_id()` returns the server's eight-byte ID.
`matches(header)` checks a destination ID. A caller that supplies its own
UDP dispatcher also checks the source address. All `now` arguments use
the same monotonic clock in milliseconds.

`receive` removes packet protection in place and reports whether the
datagram contained an accepted packet. Invalid authentication causes a
packet to be discarded. An authenticated protocol failure queues a
transport CONNECTION_CLOSE for the next `transmit` call. Its code
identifies the [transport error](https://www.rfc-editor.org/rfc/rfc9000#section-20.1)
or [TLS alert](https://www.rfc-editor.org/rfc/rfc9001#section-4.8).
`error::frame_encoding` identifies invalid transport frames.
`error::stream_state` identifies operations that the stream direction
or state prohibits. Packet keys and the address validation budget must
permit transmission of the close. `connected()` indicates that the client has authenticated
the handshake and the application can use streams. `closed()` indicates
that the dispatcher can release the connection.

`transmit` clears the output and produces at most one datagram. The caller
sends that datagram and repeats until the function returns `FALSE`. The
caller also invokes `transmit` on timer ticks to process loss detection,
probes and idle expiration. The sender tracks acknowledgements separately
for Initial, Handshake and application packets. Address validation,
congestion control and peer flow control constrain transmission.

A fresh application packet can carry complete STREAM frames from
several streams. Each frame consumes credit on its own stream. A
retransmission carries the outstanding frames under a new packet number.
Resetting one stream removes its bytes from future transmissions. The
congestion window accounts for the size of the packet that was sent.
An acknowledgement of the current or immediately preceding transmission
releases the outstanding writes carried by that packet. Later writes
have independent packet numbers. A short header reserves space for a
single acknowledgement range. If additional ranges exceed the available
space, the sender transmits a separate acknowledgement before the data.

### Datagram size

A connection starts with a 1,200-byte UDP payload limit.
`quic::serve` requests [unfragmented transmission](../net/udp-session.md#prevent_fragmentation)
on its socket. When the socket supports the option, the handshake has
completed and the send queue has room, the sender can test a larger
datagram with PING and PADDING. The probe size is the smaller of the
peer's `max_udp_payload_size` and 1,452 bytes, which leaves space for
the IPv6 and UDP headers on a 1,500-byte path. A standalone
`server_connection` uses the base size.

An authenticated acknowledgement of the pending probe enables the
larger size. After three successive losses of large packets, the sender
returns to the base size. It splits outstanding frames as needed and
preserves the stream offsets and final sizes. An acknowledgement of a
packet replaced by this split cannot release the new transmissions.
The queue reserves an additional STREAM header for each oversized
payload. [RFC 9000 section 14](https://www.rfc-editor.org/rfc/rfc9000#section-14)
defines QUIC datagram sizing.

### Stream operations

| Operation | Contract |
| --- | --- |
| `read_stream(event)` | Returns `TRUE` for each new contiguous range or stream termination. |
| `stream_bytes(id)` | Returns a view of the contiguous received prefix, including previously delivered bytes. |
| `write_capacity(id)` | Reports the available credit and queue space for an existing writable stream. |
| `request_write(id)` | Registers one write notification for an existing open send side. An unknown, receive-only or closed stream raises `error::invalid_state`. |
| `next_writable()` | Consumes a notification and returns its stream ID. The optional is empty when no registered stream can proceed. |
| `write_stream(@id id, @data bytes, @fin fin)` | Queues a copy of the bytes. Insufficient credit returns `FALSE`. A successful final write closes the sending side. |
| `write_closed(id)` | Reports whether the sending side has finished or reset. |
| `reset_stream(@id id, @code code)` | Stops sending and queues a RESET_STREAM frame. |
| `retire_stream(id)` | Marks a completed client-initiated stream for release after acknowledgement of any queued writes. |
| `close(...)` | Abandons pending stream writes and queues an application close. |

Repeated requests for the same stream coalesce. A registered stream becomes
ready when stream credit, connection credit and queue space permit a write.
A stopped send side becomes ready even when the connection has no credit.
The caller checks `write_closed(id)` before sending. A notification, a
successful write of data, a final write or retirement consumes the registration.
The application calls `request_write(id)` again if it has more data to send
and the stream is blocked.

The application close travels in one packet. The sender shortens a UTF-8
reason at a character boundary when the frame would exceed the 1200-byte
datagram size. The available space depends on the connection ID and the
encoded error code. [RFC 9000 section 19.19](https://www.rfc-editor.org/rfc/rfc9000#section-19.19)
defines the frame.

`stream_event_view` contains `id`, the starting `offset`, a `data` view,
`fin`, `reset` and the reset `code`. A reset reports the final offset.
The next receive or stream mutation can invalidate views of stream data.

## Wire encoding and packet protection

`read_integer` and `write_integer` operate on QUIC variable-length
integers from zero through `quic::maximum_integer` (2⁶² − 1).
The writer uses the shortest legal encoding. `read_field` and
`write_field` process a length-prefixed range. `decode_number` recovers
a packet number from the truncated value, encoded width and expected
next number.

`packet_header_view(@datagram bytes, @short_id_length length)` parses one
packet header. Its ID and token fields reference the datagram. `size`
locates the next coalesced packet. `number_offset` locates the protected
packet number. `packet_key(@secret secret, @suite suite)` derives the
packet and header protection keys. `open` operates in place and returns
a `packet_view` with the number, key phase and a payload view.
`seal` appends a protected packet, including any required padding.

`reassembly.insert(@offset offset, @data bytes, @limit limit, @fin fin)`
stores a CRYPTO or STREAM fragment. The limit defaults to the addressable
range. Each end offset must fit a QUIC integer. The connection supplies
the negotiated flow-control limit for a stream. `bytes()` returns a view of the
contiguous prefix until the next insertion. `extent()` reports the highest
end offset, including gaps. `complete()` requires a final offset and all
preceding bytes. Overlapping fragments must agree on each shared byte.

## Example

The program derives the server Initial key for the connection ID in [RFC 9001, Appendix A](https://www.rfc-editor.org/rfc/rfc9001#appendix-A).

```quxlang
--8<-- "example-programs/reference-programs/quic_initial/main.qxs"
```

### Output

```text
--8<-- "example-programs/reference-programs/quic_initial/expected-output.txt"
```
