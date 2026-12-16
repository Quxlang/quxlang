package main

import (
	"bytes"
	"crypto"
	"crypto/aes"
	"crypto/cipher"
	"crypto/ecdh"
	"crypto/hkdf"
	"crypto/hmac"
	"crypto/rand"
	"crypto/rsa"
	"crypto/sha256"
	"encoding/binary"
	"encoding/hex"
)

type wire []byte

func (w *wire) take(n int) []byte {
	require(n >= 0 && n <= len(*w), "truncated message, wanted %d bytes, have %d", n, len(*w))
	field := (*w)[:n:n]
	*w = (*w)[n:]
	return field
}

func (w *wire) number(width int) int {
	n := 0
	for _, b := range w.take(width) {
		n = n<<8 | int(b)
	}
	return n
}

func (w *wire) vector(width int) wire { return w.take(w.number(width)) }

func join(fields ...[]byte) []byte { return bytes.Join(fields, nil) }

func vector(width int, b []byte) []byte {
	size := binary.BigEndian.AppendUint32(nil, uint32(len(b)))
	return join(size[4-width:], b)
}

func encoded(s string) []byte {
	b, err := hex.DecodeString(s)
	check(err)
	return b
}

func randomBytes(n int) []byte {
	data := make([]byte, n)
	_, err := rand.Read(data)
	check(err)
	return data
}

func digest(b []byte) []byte {
	sum := sha256.Sum256(b)
	return sum[:]
}

func extract(secret, salt []byte) []byte {
	key, err := hkdf.Extract(sha256.New, secret, salt)
	check(err)
	return key
}

func expand(secret []byte, label string, context []byte, n int) []byte {
	info := join(binary.BigEndian.AppendUint16(nil, uint16(n)), vector(1, []byte("tls13 "+label)), vector(1, context))
	key, err := hkdf.Expand(sha256.New, secret, string(info), n)
	check(err)
	return key
}

func finished(secret, transcript []byte) []byte {
	h := hmac.New(sha256.New, expand(secret, "finished", nil, 32))
	h.Write(digest(transcript))
	return join([]byte{20, 0, 0, 32}, h.Sum(nil))
}

type traffic struct {
	aead cipher.AEAD
	iv   []byte
}

func protect(secret []byte, prefix string) traffic {
	block, err := aes.NewCipher(expand(secret, prefix+"key", nil, 16))
	check(err)
	aead, err := cipher.NewGCM(block)
	check(err)
	return traffic{aead, expand(secret, prefix+"iv", nil, 12)}
}

func (t traffic) nonce(sequence uint64) []byte {
	n := bytes.Clone(t.iv)
	binary.BigEndian.PutUint64(n[4:], binary.BigEndian.Uint64(n[4:])^sequence)
	return n
}

// The test peer offers a single cipher suite and controls record boundaries and QUIC packet numbers.
type handshake struct {
	key                                                            *ecdh.PrivateKey
	suite                                                          uint16
	protocol                                                       string
	parameters                                                     wire
	transcript                                                     []byte
	master, clientHandshake, serverHandshake, clientApp, serverApp []byte
}

func begin(protocol string, parameters []byte, suite uint16) *handshake {
	key, err := ecdh.X25519().GenerateKey(rand.Reader)
	check(err)
	extensions := join(
		encoded("002b0003020304000d000400020804000a00040002001d"),
		encoded("003300260024001d0020"), key.PublicKey().Bytes(),
		[]byte{0, 16}, vector(2, vector(2, vector(1, []byte(protocol)))),
	)
	if parameters != nil {
		extensions = join(extensions, []byte{0, 57}, vector(2, parameters))
	}
	ciphers := vector(2, binary.BigEndian.AppendUint16(nil, suite))
	body := join([]byte{3, 3}, randomBytes(32), []byte{0}, ciphers, []byte{1, 0}, vector(2, extensions))
	return &handshake{key: key, suite: suite, protocol: protocol, transcript: join([]byte{1}, vector(3, body))}
}

func extensions(data wire) map[int]wire {
	result := make(map[int]wire)
	for len(data) > 0 {
		kind := data.number(2)
		_, seen := result[kind]
		require(!seen, "duplicate extension %d", kind)
		result[kind] = data.vector(2)
	}
	return result
}

func (h *handshake) receiveHello(message []byte) {
	data := wire(message)
	require(data.number(1) == 2 && data.number(3) == len(data) && data.number(2) == 0x303, "invalid ServerHello")
	data.take(32)
	require(len(data.vector(1)) == 0 && data.number(2) == int(h.suite) && data.number(1) == 0, "unexpected cipher suite or session")
	fields := extensions(data.vector(2))
	share := fields[51]
	require(len(data) == 0 && bytes.Equal(fields[43], []byte{3, 4}) && share.number(2) == 29, "invalid TLS version or key share")
	public, err := ecdh.X25519().NewPublicKey(share.vector(2))
	check(err)
	shared, err := h.key.ECDH(public)
	check(err)
	h.transcript = append(h.transcript, message...)
	zeros := make([]byte, 32)
	early := extract(zeros, zeros)
	handshakeKey := extract(shared, expand(early, "derived", digest(nil), 32))
	h.clientHandshake = expand(handshakeKey, "c hs traffic", digest(h.transcript), 32)
	h.serverHandshake = expand(handshakeKey, "s hs traffic", digest(h.transcript), 32)
	h.master = extract(zeros, expand(handshakeKey, "derived", digest(nil), 32))
}

func (h *handshake) authenticate(id identity, flight wire) []byte {
	for _, kind := range []int{8, 11, 15, 20} {
		message := flight
		require(flight.number(1) == kind, "expected handshake message %d", kind)
		body := flight.vector(3)
		message = message[:len(message)-len(flight)]
		switch kind {
		case 8:
			fields := extensions(body.vector(2))
			require(bytes.Equal(fields[16], vector(2, vector(1, []byte(h.protocol)))), "unexpected ALPN selection")
			require((len(fields[57]) > 0) == (h.protocol == "h3"), "invalid transport parameters")
			h.parameters = fields[57]
		case 11:
			require(len(body.vector(1)) == 0, "unexpected certificate request context")
			chain := body.vector(3)
			require(bytes.Equal(chain.vector(3), id.leaf), "unexpected certificate")
		case 15:
			require(body.number(2) == 0x804, "unexpected signature scheme")
			signed := join(bytes.Repeat([]byte{32}, 64), []byte("TLS 1.3, server CertificateVerify\x00"), digest(h.transcript))
			check(rsa.VerifyPSS(&id.private.PublicKey, crypto.SHA256, digest(signed), body.vector(2), &rsa.PSSOptions{SaltLength: 32}))
		case 20:
			require(hmac.Equal(message, finished(h.serverHandshake, h.transcript)), "invalid server Finished")
		}
		h.transcript = append(h.transcript, message...)
	}
	require(len(flight) == 0, "unexpected handshake suffix")
	h.clientApp = expand(h.master, "c ap traffic", digest(h.transcript), 32)
	h.serverApp = expand(h.master, "s ap traffic", digest(h.transcript), 32)
	return finished(h.clientHandshake, h.transcript)
}
