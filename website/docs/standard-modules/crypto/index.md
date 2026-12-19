# Module `crypto`

The `crypto` module implements hashing, key derivation, key agreement,
authenticated encryption and server signatures in Quxlang. The
[`tls`](../tls/index.md) and [`quic`](../quic/index.md) modules use these
primitives. Public byte ranges use [`io::buffer_ref` and
`io::buffer_const_ref`](../io/buffer-ref.md).

!!! warning "Experimental transport"
    The cryptographic implementations are experimental and unvalidated.

## Random bytes and comparison

```quxlang
::secure_random FUNCTION(@output io::buffer_ref)
::equal_bytes FUNCTION(@left io::buffer_const_ref, @right io::buffer_const_ref): BOOL
```

`secure_random` fills the entire range from the operating system's random
source. Linux uses `getrandom`, FreeBSD, OpenBSD and macOS use `getentropy` and Windows uses
`ProcessPrng`. The function accepts an empty range. An operating system
failure throws `crypto::entropy_failure` and invalidates the entire result.

`equal_bytes` first compares the lengths. It accumulates all byte differences
for equal-length inputs before reporting equality. Buffer views also provide
`content_equals` for ordinary byte comparisons.

## Base64 and WebSocket handshakes

```quxlang
::decode_base64 FUNCTION(@ARG:input io::buffer_const_ref): io::buffer
::write_base64 FUNCTION(@input io::buffer_const_ref, @output MUT& io::byte_writer)

::sha1 STRUCT
.CONSTRUCTOR FUNCTION()
.update FUNCTION(@ARG:input io::buffer_const_ref) MUT
.digest FUNCTION() CONST: [20]BYTE
```

`write_base64` appends the standard Base64 encoding with padding and
without line breaks. `decode_base64` returns the decoded bytes in an
owning buffer. Invalid digits, whitespace, missing or misplaced padding,
and nonzero padding bits throw `crypto::invalid_encoding`.

The [WebSocket handshake](../http/index.md#websocket-sessions) uses SHA-1
for the protocol's accept value. Successive `update` calls hash the
concatenation of their inputs. `digest` returns the 20-byte digest in
big-endian order and preserves the current hash state.

## SHA-256 and HKDF

```quxlang
::sha256 STRUCT
.CONSTRUCTOR FUNCTION()
.update FUNCTION(@ARG:input io::buffer_const_ref) MUT
.digest FUNCTION() CONST: [32]BYTE

::hmac_sha256 STRUCT
.CONSTRUCTOR FUNCTION(@key io::buffer_const_ref)
.update FUNCTION(@ARG:input io::buffer_const_ref) MUT
.digest FUNCTION() CONST: [32]BYTE

::hkdf_extract FUNCTION(@salt io::buffer_const_ref, @input io::buffer_const_ref): [32]BYTE
::hkdf_expand FUNCTION(@key CONST& [32]BYTE, @info io::buffer_const_ref, @output io::buffer_ref)
```

`update` consumes an input range immediately. `digest` finalizes a copy
of the current state, so subsequent calls to `update` extend the same
message. The HMAC constructor processes the key during construction.

The extraction and expansion steps implement [HKDF with SHA-256](https://www.rfc-editor.org/rfc/rfc5869).
`hkdf_expand` writes the requested number of bytes. A request above
8,160 bytes exceeds the 255-block limit and throws `io::invalid_transfer_size`.
Output storage must be disjoint from the input key and context.

## X25519

```quxlang
::x25519_public FUNCTION(@scalar CONST& [32]BYTE): [32]BYTE
::x25519 FUNCTION(@scalar CONST& [32]BYTE, @point CONST& [32]BYTE): [32]BYTE
```

`x25519_public` derives the public key for a scalar. `x25519` takes the
scalar and a peer public key in the [RFC 7748](https://www.rfc-editor.org/rfc/rfc7748)
wire encoding. An all-zero shared secret throws `crypto::invalid_peer_key`.
The application protocol authenticates the exchange and derives traffic
keys from the shared secret.

## Example

The program generates two private scalars and verifies agreement between the two parties.

```quxlang
--8<-- "example-programs/reference-programs/crypto_exchange/main.qxs"
```

### Output

```text
--8<-- "example-programs/reference-programs/crypto_exchange/expected-output.txt"
```

## Authenticated encryption

```quxlang
::chacha20_poly1305_seal FUNCTION(@key CONST& [32]BYTE, @nonce CONST& [12]BYTE,
  @associated io::buffer_const_ref, @data io::buffer_ref): [16]BYTE
::chacha20_poly1305_open FUNCTION(@key CONST& [32]BYTE, @nonce CONST& [12]BYTE,
  @associated io::buffer_const_ref, @data io::buffer_ref, @tag io::buffer_const_ref): BOOL

::aes128_gcm_accelerated FUNCTION(): BOOL
::aes128_gcm STRUCT
.CONSTRUCTOR FUNCTION(@key CONST& [16]BYTE)
.seal FUNCTION(@nonce CONST& [12]BYTE, @associated io::buffer_const_ref, @data io::buffer_ref) CONST: [16]BYTE
.open FUNCTION(@nonce CONST& [12]BYTE, @associated io::buffer_const_ref, @data io::buffer_ref,
  @tag io::buffer_const_ref) CONST: BOOL
```

Both algorithms use a 12-byte nonce and a detached 16-byte tag. Each
encryption under a given key requires a unique nonce. The associated
data is authenticated in cleartext. The writable range must be disjoint
from the other arguments.

Sealing replaces the plaintext with ciphertext and returns the tag.
Opening checks the full tag before decrypting. A tag mismatch returns
`FALSE` and preserves the ciphertext. Successful authentication returns
`TRUE` and replaces the ciphertext with plaintext. Oversized encryption
inputs throw `io::invalid_transfer_size`.

`crypto::chacha20_block` produces 16 words from a key, nonce and 32-bit
counter. `crypto::aes128(@key key).encrypt_block(input)` encrypts one
16-byte block. QUIC uses the block operations for header protection.

`crypto::aes128_gcm_accelerated()` reports whether the native implementation
uses processor instructions for both AES rounds and GHASH. The runtime
checks for AES and polynomial multiplication on ARM64 and for AES-NI,
PCLMULQDQ and SSSE3 on x64. Both implementations encrypt four independent
counters per group. Precomputed powers of the GHASH key let one polynomial
reduction cover eight blocks on ARM64 and four on x64. Constant evaluation
uses the portable implementation and reports `FALSE`.

## RSA server credentials

```quxlang
::rsa_private_key STRUCT ROOTED
.CONSTRUCTOR FUNCTION(@pem io::buffer_const_ref)
.check_certificate FUNCTION(@certificate io::buffer_const_ref) CONST
.sign_pss_sha256 FUNCTION(@digest CONST& [32]BYTE, @output MUT& io::byte_writer) CONST
```

The constructor reads one unencrypted two-prime PKCS #1 or PKCS #8 PEM key.
The modulus must have at least 2,048 bits. The public exponent must be
65,537. The constructor checks the product of the two factors, the
reduced private exponents and the modular inverse used to recombine
the residues. `check_certificate` compares
the RSA public key in a DER certificate with the private key. Certificate
chain trust, name matching and validity dates are outside this operation.

`sign_pss_sha256` appends a modulus-sized [RSA-PSS](https://www.rfc-editor.org/rfc/rfc8017)
signature to the writer. The input is a SHA-256 digest. The signature
uses MGF1 with SHA-256 and a fresh 32-byte salt. The encoding uses one
bit less than the modulus. Each private operation computes a residue
modulo each prime. It blinds each exponent with an independent random
128-bit multiplier of the corresponding prime minus one. The signer
recombines the residues using the Chinese remainder theorem and checks
the signature with the public exponent before appending it.

`pem_reader` references its input. `read(@label label)` decodes the next
matching block into an owned buffer. `der_field` consumes a tagged
field from a byte reader and returns a view of its contents.
`certificate_public_key` locates the certificate's SubjectPublicKeyInfo.
Malformed encodings and unsupported keys can throw `crypto::invalid_encoding`,
`crypto::invalid_key` or a byte reader error. Signing also requires
`secure_random` to succeed.
