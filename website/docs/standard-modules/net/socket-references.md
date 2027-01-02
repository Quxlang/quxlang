# Socket reference types

Module `net` · source file `socket_refs.qxs`

`net::tcp_connection_ref`, `net::tcp_listener_ref`, and `net::udp_session_ref`
are non-owning references to one native socket. On Linux, FreeBSD, OpenBSD and macOS, a reference contains the native descriptor.
On Windows, each reference contains the native handle. The
corresponding [socket owner types](socket-owners.md) add exclusive ownership
and close the socket automatically. This page specifies the members that the
three reference types share; the operations of each transport are specified in
[`net::tcp_connection`](tcp-connection.md),
[`net::tcp_listener`](tcp-listener.md), and
[`net::udp_session`](udp-session.md).

## Declarations

```quxlang
::tcp_connection_ref ALIAS socket_reference#(@kind socket_kind::connection);
::tcp_listener_ref ALIAS socket_reference#(@kind socket_kind::listener);
::udp_session_ref ALIAS socket_reference#(@kind socket_kind::datagram);
```

The three names are aliases of specializations of one structure template,
`socket_reference`, which is private to the module together with its value
parameter type `socket_kind`. Programs name the aliases. The template selects
the transport-specific members of each specialization with
[`INCLUDE_IF`](../../reference/availability-and-targets.md) conditions on
`kind`, so a member such as `listen` exists only in `tcp_listener_ref`.

The structure is copyable. Its `CONST` members operate on the referenced socket.

| Reference type | Owner type | Transport | Transport-specific members |
| --- | --- | --- | --- |
| `tcp_connection_ref` | [`tcp_connection`](tcp-connection.md) | TCP stream | `connect`, `read`, `write`, `shutdown`, [`interrupt`](tcp-connection.md#interrupt), `async_connect` and [byte transfers](socket-operations.md#tcp-byte-transfers) |
| `tcp_listener_ref` | [`tcp_listener`](tcp-listener.md) | TCP listening socket | `listen`, `accept`, `async_accept` |
| `udp_session_ref` | [`udp_session`](udp-session.md) | UDP | `send`, `receive`, `async_send`, `async_receive` |

The six `async_` members accept a mutable reference to `io::async_runtime` and return a future. In a coroutine launched on the runtime, the corresponding `connect`, `accept`, `read`, `write`, `send`,
or `receive` member suspends until the operation completes.
[Socket operations](socket-operations.md)

## Member summary

The following members exist in all three reference types.

| Member | Description |
| --- | --- |
| [`CONSTRUCTOR`](#constructor) | Creates an invalid reference. |
| [`is_valid`](#is_valid) | Reports whether the reference stores a socket handle. |
| [`local_endpoint`](#local_endpoint) | Returns the local address and port of the socket. |
| [`bind`](#bind) | Binds the socket to a local endpoint. |
| [`set_receive_buffer_size`](#set_receive_buffer_size) | Requests receive queue space in bytes. |
| [`close`](#close) | Closes the socket. |

## Obtaining a reference

A valid reference originates from a socket owner:
[`reference`](socket-owners.md#reference) returns a reference while the owner
keeps the closing obligation, and [`release`](socket-owners.md#release) returns
a reference together with the closing obligation. The constructor that takes a
native handle is private to the module, so a program cannot wrap a descriptor
that another interface produced.

## Lifetime and concurrency contract

- A reference does not extend the lifetime of its socket. The socket is closed
  exactly once, by its owner or by one call of [`close`](#close), after every
  pending operation on the socket has completed.
- Copies retain their native values after closure. The caller keeps the socket open through completion and discards every copy after closing it.
- The caller serializes the operations of each direction. One receiving
  operation (`read`, `receive`, `accept`) and one sending operation (`write`,
  `send`, `connect`) can be in progress on one socket at the same time; two
  operations of the same direction cannot.

## Member functions

### `CONSTRUCTOR`

```quxlang
.CONSTRUCTOR FUNCTION()
```

Creates an invalid reference. Linux, FreeBSD, OpenBSD and macOS store descriptor `-1`.
Windows stores the invalid native socket value.

### `is_valid`

```quxlang
.is_valid FUNCTION() CONST: BOOL
```

The function checks the stored native value. A reference can report `TRUE` after another reference closes the socket.

### `local_endpoint`

```quxlang
.local_endpoint FUNCTION() CONST: endpoint
```

Queries the operating system for the local name of the socket.

**Return value**: the local [`net::endpoint`](address.md#netendpoint). For a
socket bound with port zero, the result contains the port that the operating
system selected. The local port of an accepted connection is the port of the
listener. For a socket that is not bound, the outcome is that of the native
query of the target: on macOS, the function returns an endpoint whose port is
zero.

**Exceptions**: a failed native query throws the translated
[`net::error`](error.md); an invalid reference throws `error::closed`. A local
name whose address family is neither IPv4 nor IPv6 throws
`error::invalid_argument`.

### `bind`

```quxlang
.bind FUNCTION(@endpoint CONST& endpoint) CONST
```

Binds the socket to the local address and port of `endpoint`.

**Parameters**: `endpoint` is the local endpoint. Port zero selects an
ephemeral port, which [`local_endpoint`](#local_endpoint) reports afterwards.

**Exceptions**: a failed native call throws the translated
[`net::error`](error.md). An endpoint that another socket already occupies
throws `error::address_in_use`, an address that is not local to the host throws
`error::address_unavailable`, and an invalid reference throws `error::closed`.
On macOS, an endpoint whose IP version differs from the version of the socket,
and a second `bind` of a socket that is already bound, throw
`error::invalid_argument`.

On Linux, [TCP listener groups](tcp-listener.md) and
[UDP session groups](udp-session.md#udp-session-groups) can enable
`SO_REUSEPORT` before binding several sockets to a common endpoint.

### `set_receive_buffer_size`

```quxlang
.set_receive_buffer_size FUNCTION(@ARG:bytes SZ) CONST
```

The reference requests `bytes` of receive queue space through `SO_RCVBUF`.
The kernel can adjust the capacity to account for socket limits and packet
metadata. The change applies to every reference to the socket.
Zero and values above 2,147,483,647 raise `error::invalid_argument`.
A native failure raises the translated [`net::error`](error.md).

### `close`

```quxlang
.close FUNCTION() CONST: BOOL
```

Closes the referenced socket with one native call.

**Return value**: `TRUE` when the native close reports success, and `TRUE`
without a native call for an invalid reference. `FALSE` when the native close
fails.

The caller finishes all operations and has exclusive access to the socket
during closure. The caller discards every copy after a successful close.

## Target restrictions

The reference types are declared on Linux, FreeBSD, OpenBSD, macOS, and Windows. The socket
ABI uses `I32` descriptors on Linux, FreeBSD, OpenBSD and macOS and `UINTPTR` handles on Windows.
[Windows descriptor lifetime](../io/io-descriptor-ref.md)

## Example

```quxlang
--8<-- "example-programs/reference-programs/socket_reference/main.qxs"
```

Output on macOS ARM64:

```text
--8<-- "example-programs/reference-programs/socket_reference/expected-output.txt"
```

## Scoped TCP reads on FreeBSD, OpenBSD and macOS

`net::kqueue_tcp_reader(@runtime, @socket)` references an `io::async_runtime` and a `net::tcp_connection_ref`. Construction installs a persistent read watch. `AWAIT(reader.read_bytes(@buffer_ref bytes))` fills the destination and resumes with `VOID`, or throws `io::unexpected_eof`. Supplying `@read_count WRITE& SZ` permits a short EOF result and initializes the count. `read_bytes_partial` reads one available prefix; zero at EOF requires the same output argument. An output count remains valid through completion. The reader permits one pending read. The destination must outlive that read, and the socket and runtime must outlive the reader.

A completed buffer can pass to another runtime under its usual ownership rules. To transfer a long-lived read loop, finish the pending read, destroy the source reader, then construct a reader for the same open connection on the destination runtime. Its first read observes data already buffered on the socket.

## See also

- [Socket owner types](socket-owners.md)
- [`net::tcp_connection`](tcp-connection.md)
- [`net::tcp_listener`](tcp-listener.md)
- [`net::udp_session`](udp-session.md)
- [Socket operations](socket-operations.md)
- [`net::endpoint`](address.md#netendpoint)
- [`net::error`](error.md)
