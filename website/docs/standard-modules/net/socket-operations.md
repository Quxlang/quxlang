# Socket operations

Module `net` · source files `socket_refs.qxs`, `socket_owners.qxs`, `socket_operations_io_uring.qxs`, `socket_operations_epoll.qxs`, `socket_operations_kqueue.qxs`, `socket_operations_windows.qxs`, `socket_windows_requests.qxs`

The `net` module has six socket operations that can wait for the network:
`connect`, `accept`, `read`, `write`, `send`, and `receive`. Each operation is
available in three forms with one result and one set of failure conditions: a
synchronous function, a function that returns a future, and a coroutine. This
page specifies the three forms, the lifetime and concurrency contract that they
share, the properties of the sockets that the module creates, and the native
mechanism behind each form on every target. The parameters and results of the
individual operations are specified on the pages of
[`net::tcp_connection`](tcp-connection.md),
[`net::tcp_listener`](tcp-listener.md), and
[`net::udp_session`](udp-session.md).

The source files that this page covers declare no public name. Their
declarations are private to the module and implement the public members of the
[owner](socket-owners.md) and [reference](socket-references.md) types.

## Operation summary

| Operation | Declared in | Synchronous and coroutine name | Future name | Result |
| --- | --- | --- | --- | --- |
| Connect | `tcp_connection`, `tcp_connection_ref` | [`connect`](tcp-connection.md#connect) | `async_connect` | `VOID` |
| Accept | `tcp_listener`, `tcp_listener_ref` | [`accept`](tcp-listener.md#accept) | `async_accept` | `tcp_connection` |
| Read | `tcp_connection`, `tcp_connection_ref` | [`read`](tcp-connection.md#read) | `async_read` | `SZ` |
| Write | `tcp_connection`, `tcp_connection_ref` | [`write`](tcp-connection.md#write) | `async_write` | `SZ` |
| Send | `udp_session`, `udp_session_ref` | [`send`](udp-session.md#send) | `async_send` | `SZ` |
| Receive | `udp_session`, `udp_session_ref` | [`receive`](udp-session.md#receive) | `async_receive` | `datagram_result` |

The operations `bind`, `listen`, `shutdown`, `local_endpoint`, and `close`
complete without waiting for the network and have a synchronous form only.

## Synchronous form

```quxlang
VAR received SZ := connection.read(@buffer buffer);
```

A call without an execution controller selects the synchronous overload. A
coroutine controller without a socket submission interface also selects it.
The function blocks the calling thread until completion. A native socket
failure throws [`net::error`](error.md).

The synchronous form requires no runtime and starts no thread. The function has
no time limit: a `read` on a connection whose peer sends nothing, and an
`accept` on a listener that no client contacts, do not return.

## Future form

```quxlang
VAR runtime io::async_runtime;
VAR pending := connection.async_read(@runtime runtime, @buffer buffer);
VAR received SZ := pending.get();
```

Each `async_` function takes a mutable reference to `io::async_runtime`. The runtime takes ownership of the operation and
returns a single-consumer `std::future` of its result type. For example,
`async_connect` returns `std::future#VOID`, and `async_accept` returns
`std::future#net::tcp_connection`. [Future contract](../std/future.md)

- The function starts the operation on the calling thread and returns without
  waiting for its completion. An operation that completes during the start
  produces a future that is already ready.
- The runtime processes pending operations through its native completion or
  readiness queue. Its scheduler and file workers are available for other work.
- A failure is stored in the future, and `get` or `AWAIT` rethrows it. The
  `async_` function itself does not throw `net::error`.
- The function copies the non-owning socket descriptor, the buffer reference, and the endpoint
  argument into the operation at the call.

## Coroutine form

```quxlang
::read FUNCTION(@connection net::tcp_connection_ref, @buffer io::buffer_ref) ASYNC: SZ
{
  RETURN connection.read(@buffer buffer);
}
```

`ON(runtime) RUN` uses `io::async_controller` to adapt all six socket operations. Nested coroutine calls and coroutines launched with `GO` inherit the selected runtime.

For an ordinary socket call under `io::async_controller`, the calling frame
holds the native operation at a stable address and awaits it directly. On
Linux the runtime selects the io_uring or epoll operation when the frame
constructs the awaitable. A directly launched member, such as `ON(runtime) RUN listener.accept()`,
awaits the same operation in the launched coroutine and returns its result through the launch future.
Immediate completion lets the caller continue in its current
activation. A pending operation schedules the continuation when it completes.
[Asynchronous I/O runtime](../io/async-runtime.md) ·
[I/O controller](../io/async-controller.md)

## Lifetime and concurrency contract

Buffer references pass by value. A launched operation retains its range
description, including when the argument is a temporary subrange or a mutable
view converted to a constant view. The referenced byte storage remains
caller-owned and must outlive completion.

- The socket remains open until every operation on it has completed. Closing a
  socket, destroying its owner, or assigning to its owner while an operation is
  pending violates the contract.
- The storage that a `buffer` argument designates remains alive until the
  operation completes: until the synchronous function returns, until the future
  is ready, or until the coroutine resumes.
- For the coroutine form called through an owner, the owner object remains
  alive and at its address until the coroutine resumes, as
  [Socket owner types](socket-owners.md#stability-during-coroutine-operations)
  specifies.
- The caller serializes the operations of each direction on one socket. One
  receiving operation and one sending operation can be pending at the same
  time.
- Both runtimes wait for pending socket operations during `drain()` and
  destruction. An `accept` on a listener with no incoming connection can keep
  the drain pending indefinitely.
- On Windows, each overlapped submission requires an unassociated socket or a socket already associated with the runtime’s port and completion key. The caller keeps the socket open through completion and retires all non-owning references upon closure. [Windows descriptor ownership](../io/io-descriptor-ref.md)

## TCP byte transfers

TCP connections and connection references provide `read_bytes`, `write_bytes`, and `write_bytes_partial`. `write_bytes` completes the entire source range or throws; `write_bytes_partial` returns the prefix from one transfer. Both write families accept `buffer_const_ref` or an owned buffer and derive their byte count from that range. Mutable views convert to constant views. A `read_bytes` call with `@buffer_ref` returns `VOID`; an allocating read returns `io::buffer`. `read_bytes` consumes successive prefixes until the selected range is filled. Early orderly shutdown throws `io::unexpected_eof` unless `@read_count WRITE& SZ` is supplied. That output permits a short EOF result and receives the total byte count. This rule applies to both `@max_bytes` and `@exact_bytes`. The output storage remains valid through asynchronous completion. The lower-level `read` operation continues to return one available prefix. A cancelled transfer throws `io::operation_cancelled`. [Byte transfers](../io/async-runtime.md#byte-transfers)

## Socket creation

The address constructor of an [owner type](socket-owners.md#constructor) and
the `accept` operation create native sockets. The module configures every such
socket before the program receives it:

| Target | Creation | Properties |
| --- | --- | --- |
| Linux | One `socket` call, or one `accept4` call for an accepted connection, with the nonblocking and close-on-exec flags | Nonblocking. Not inherited by a new program image. Sends pass the no-signal flag, so a write to a closed connection raises no `SIGPIPE`. |
| FreeBSD and OpenBSD | `socket` and `accept4` set nonblocking and close-on-exec flags atomically. | Send operations pass `MSG_NOSIGNAL`. |
| macOS | A new socket uses three configuration calls. An accepted socket inherits nonblocking and no-signal behavior from the listener and sets close-on-exec with one call | Close-on-exec, nonblocking, and the `SO_NOSIGPIPE` option. A failed configuration call closes the socket and throws the translated error. |
| Windows | One Winsock startup call (version 2.2) per socket, then socket creation with the overlapped and no-inherit flags | Blocking mode with support for overlapped I/O. Not inherited by a child process. `close` releases the startup reference. |

A TCP socket uses the stream type with the TCP protocol, and a UDP socket uses
the datagram type with the UDP protocol. The address family is IPv4 or IPv6
according to the address given at creation. Linux socket groups can enable
`SO_REUSEPORT` before binding. References support
[`set_receive_buffer_size`](socket-references.md#set_receive_buffer_size),
and UDP references support [`prevent_fragmentation`](udp-session.md#prevent_fragmentation).

## Platform implementations

Each backend defines a distinct request structure for each of the six
asynchronous socket operations. The request refers to the socket and any
caller-supplied payload buffer through completion.

On Linux, `async_runtime` selects io_uring when the option permits it and
the kernel accepts the rings. Otherwise it uses epoll. On FreeBSD, OpenBSD and macOS the runtime
uses kqueue, and on Windows it uses an I/O completion port. [`io::async_runtime`](../io/async-runtime.md)

| Target | Synchronous form | Future and coroutine forms |
| --- | --- | --- |
| Linux, io_uring selected | Nonblocking native call followed by `ppoll` and a retry if the call would block | Operations submit to a worker ring. UDP operations can complete through nonblocking socket calls on the submitting worker. |
| Linux, epoll selected | As above | The submitting thread attempts the nonblocking operation. The runtime waits for epoll readiness after a would-block result. |
| FreeBSD, OpenBSD and macOS | The calling thread retries a nonblocking native call after `poll` indicates readiness. | As for the Linux epoll backend, with a one-shot kqueue event as the readiness registration |
| Windows | Blocking Winsock call | Overlapped Winsock call whose completion packet is delivered to the I/O completion port of the runtime |

**Readiness-based targets (FreeBSD, OpenBSD, macOS and Linux with the epoll backend)**. The
operation attempts the nonblocking native call when it is submitted. When the
call would block, the operation registers readable readiness for `accept`,
`read`, and `receive`, or writable readiness for `connect`, `write`, and
`send`. When the notification arrives, a completion
worker repeats the native call and registers a further notification after a
spurious readiness. A `connect` completes at the first writable notification;
the operation then reads the pending error of the socket to determine success
or failure. A notification that carries an error completes the operation with
the translated error.

On Linux, `io::async_runtime` tracks a pending reader and writer
independently under one epoll watch for the socket. On FreeBSD, OpenBSD and macOS, it uses the
kqueue read and write filters. On both readiness backends, an elected scheduler worker processes the native notifications.

**Synchronous waiting on Linux, FreeBSD, OpenBSD and macOS**. The synchronous form uses the same
nonblocking calls and waits with `ppoll` (Linux) or `poll` (FreeBSD, OpenBSD and macOS) without a
time limit. A wait that a signal interrupts is repeated. `connect` reads the
pending error of the socket after the socket becomes writable.

**Linux io_uring**. A worker can accept queued connections immediately.
During submission batching, accepts and nonblocking TCP writes share an
allowance of one immediate attempt per submission slot in each activation.
Outside batching, TCP writes first attempt a nonblocking send. TCP connect
and receive operations submit directly to the ring.

UDP sends and receives use the worker's immediate allowance for nonblocking
`sendto` and `recvmsg` calls. A [batch send](udp-session.md#sending-a-sequence-of-datagrams) can use one attempt for several messages. An exhausted allowance, an interruption
or an operation that would block sends the request to the ring. A UDP
operation retains the address, vector and message header until completion.
The receiver decodes the source endpoint when the caller retrieves the
result. A request that
completes with an interruption is submitted again, except for `connect`, which
reports `error::interrupted`. Accepted sockets are created nonblocking and
close-on-exec.

**Windows**. `read` and `write` use overlapped `WSARecv` and `WSASend`, `send`
and `receive` use overlapped `WSASendTo` and `WSARecvFrom`, `connect` uses
`ConnectEx`, and `accept` uses `AcceptEx`. The operation retrieves the
`ConnectEx` or `AcceptEx` entry point from the socket provider for each call.
`ConnectEx` requires a bound socket, so `connect` binds an unbound socket to
the unspecified address with an ephemeral port. `accept` creates the socket for
the incoming connection before it calls `AcceptEx`. After completion, `connect`
and `accept` apply the connection context update option to the connected
socket. A datagram that is longer than the buffer is reported as a truncated
`datagram_result`; the native message-size error is not propagated.

**Empty buffers and transfer limits**. An empty buffer completes a TCP
`read` or `write` with zero on an open socket. A UDP `receive` with an empty
buffer consumes one datagram. Its `truncated` flag distinguishes a nonempty
datagram from an empty datagram. The io_uring receive uses a zero-length
vector and reads `MSG_TRUNC` from the completed message header.
One native TCP transfer is limited to 2,147,483,647 bytes.

## Target restrictions

The module supports Linux, FreeBSD, OpenBSD, macOS, and Windows. Its public declarations carry no
[`INCLUDE_IF`](../../reference/availability-and-targets.md) condition, and the
native socket handle type on which they depend is declared for these three
targets only. The future and coroutine forms use `io::async_runtime` on all three operating systems. The option
[`io::linux_use_io_uring`](../io/index.md#module-options) selects the Linux
mechanism for the future and coroutine forms and has no effect on the
synchronous form.

## Example

The program runs an echo server and a client as two coroutines on one runtime
with a single scheduler worker. Every `accept`, `connect`, `read`, and `write`
call in the coroutines selects the coroutine form.

```quxlang
--8<-- "example-programs/reference-programs/socket_coroutines/main.qxs"
```

Output on macOS ARM64:

```text
--8<-- "example-programs/reference-programs/socket_coroutines/expected-output.txt"
```

## See also

- [`net::tcp_connection`](tcp-connection.md)
- [`net::tcp_listener`](tcp-listener.md)
- [`net::udp_session`](udp-session.md)
- [`net::error`](error.md)
- [`io::async_runtime`](../io/async-runtime.md)
- [`io::async_controller`](../io/async-controller.md)
- [`std::future`](../std/future.md)
- [Thread-pool coroutines](../../reference/thread-pool-coroutines.md)
