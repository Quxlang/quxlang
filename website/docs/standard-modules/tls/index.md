# Module `tls`

The `tls` module implements a server-side [TLS 1.3](https://www.rfc-editor.org/rfc/rfc8446)
handshake and an asynchronous record stream. The [HTTP server](../http/index.md)
uses the stream over TCP. [QUIC](../quic/index.md) uses the handshake
messages and traffic secrets directly.

!!! warning "Experimental transport"
    The transport and its cryptographic implementation are experimental/unvalidated.

## Server identity

```quxlang
::server_identity STRUCT ROOTED
.CONSTRUCTOR FUNCTION(@certificates io::buffer_const_ref, @private_key io::buffer_const_ref)
```

The certificate input contains one or more PEM `CERTIFICATE` blocks in
leaf-first order. The key must be an unencrypted RSA private key accepted
by [`crypto::rsa_private_key`](../crypto/index.md#rsa-server-credentials).
The constructor checks the leaf public key against the private key and
owns the signing key and the encoded certificate message. It reads both
input ranges during construction. A listener may share a single immutable
identity across concurrent handshakes.

## TCP stream

```quxlang
::server_stream STRUCT ROOTED
.CONSTRUCTOR FUNCTION(@socket net::tcp_connection_ref)
.handshake FUNCTION(@identity CONST& server_identity, @protocol io::buffer_const_ref,
  @maximum_client_hello SZ DEFAULT(largest_client_hello), @require_protocol BOOL DEFAULT(FALSE)) ASYNC MUT
.read FUNCTION(@buffer io::buffer_ref) ASYNC MUT: SZ
.write FUNCTION(@buffer io::buffer_const_ref) ASYNC MUT: SZ
.close FUNCTION() ASYNC MUT
```

The stream references the connected TCP socket. Its owner keeps the socket
alive through shutdown. A coroutine performs a single handshake and
serializes access to the stream. The buffers passed to each operation
must remain valid across suspension.

`tls::largest_client_hello` is the maximum encoded length allowed by the
field widths and compression method in [RFC 8446 section 4.1.2](https://www.rfc-editor.org/rfc/rfc8446#section-4.1.2).
The 131,146 bytes include the four-byte handshake header. A caller can
select a smaller `maximum_client_hello` for individual connections.

The client must offer TLS 1.3, an X25519 key share and
`rsa_pss_rsae_sha256`. The server accepts `TLS_AES_128_GCM_SHA256` and
`TLS_CHACHA20_POLY1305_SHA256`. When a client offers both, the server
prefers AES-GCM if `crypto::aes128_gcm_accelerated()` returns `TRUE` and
ChaCha20-Poly1305 otherwise. The server uses a fresh ephemeral scalar
for each handshake. A fragmented ClientHello
must fit `maximum_client_hello` bytes including its handshake header.

`protocol` names a single application protocol. A client that sends ALPN
must offer that protocol. `require_protocol` also rejects a missing ALPN
extension. The HTTP/2 listener requires `h2`. The HTTP/1.1 listener
accepts `http/1.1` and clients that omit ALPN.

`read` returns the number of authenticated application bytes copied to
the destination. An empty destination or a peer `close_notify` returns
zero. Premature transport EOF raises an error. The stream processes peer
KeyUpdate messages and replies when requested. `write` consumes at most
65,536 bytes per call. It protects each 16,384-byte record separately
and submits up to four records in one transport write. A short write
submits its final partial record immediately. A caller advances its source range by the returned
count until all bytes have been written. `close` sends `close_notify`
and retires the stream.

A failed handshake or record operation ends the session. Errors include
`tls::error` values for malformed messages, incompatible parameters,
unsupported protocols, invalid records, failed authentication, truncated
input and exhausted keys. Crypto, byte reader and network errors can
also propagate. Termination on a protocol error can close the TCP
connection without sending an alert.

## Handshake messages

```quxlang
::server_handshake STRUCT
.CONSTRUCTOR FUNCTION(@identity CONST& server_identity, @message io::buffer_const_ref,
  @protocol io::buffer_const_ref, @parameters io::buffer_const_ref DEFAULT(io::buffer_const_ref()),
  @hello MUT& io::byte_writer, @flight MUT& io::byte_writer, @require_protocol BOOL DEFAULT(FALSE))
.verify_finished FUNCTION(@message io::buffer_const_ref) CONST
```

The constructor consumes a complete ClientHello and writes the ServerHello
and the encrypted-flight plaintext into two initially empty writers.
Nonempty `parameters` select the QUIC handshake and supply the local
transport parameters. `peer_parameters` references the ClientHello.
The exchange exposes the negotiated `suite` and separate client and
server handshake and application traffic secrets. The transport calls
`verify_finished` on the complete client Finished before accepting
application input.

A nonempty `parameters` argument selects the QUIC handshake. The
ClientHello must include the QUIC transport parameters extension and
offer the selected application protocol. Missing transport parameters
raise `tls::error::missing_extension`. An absent or incompatible
application protocol raises `tls::error::unsupported_protocol`.

The server supports a single configured identity and full handshakes.
Client certificates, identity selection by server name, session tickets,
early data and HelloRetryRequest are outside this implementation.
