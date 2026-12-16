package main

import (
	"bufio"
	"bytes"
	"crypto/tls"
	"encoding/binary"
	"fmt"
	"io"
	"net"
)

func record(kind byte, body []byte) []byte {
	return join([]byte{kind, 3, 3}, vector(2, body))
}

func (keys traffic) seal(sequence uint64, kind byte, body []byte) []byte {
	plaintext := join(body, []byte{kind})
	header := binary.BigEndian.AppendUint16([]byte{23, 3, 3}, uint16(len(plaintext)+keys.aead.Overhead()))
	return keys.aead.Seal(header, keys.nonce(sequence), plaintext, header)
}

func receive(c net.Conn, kind byte, keys *traffic, sequence uint64) []byte {
	header := make([]byte, 5)
	_, err := io.ReadFull(c, header)
	check(err)
	require(header[1] == 3 && header[2] == 3, "invalid record version")
	body := make([]byte, binary.BigEndian.Uint16(header[3:]))
	_, err = io.ReadFull(c, body)
	check(err)
	if keys != nil {
		require(header[0] == 23, "expected an encrypted record")
		body, err = keys.aead.Open(nil, keys.nonce(sequence), body, header)
		check(err)
		body = bytes.TrimRight(body, "\x00")
		require(len(body) > 0 && body[len(body)-1] == kind, "incorrect encrypted content type")
		return body[:len(body)-1]
	}
	require(header[0] == kind, "incorrect plaintext content type")
	return body
}

func requireRejected(c net.Conn) {
	var b [1]byte
	n, err := c.Read(b[:])
	timeout, ok := err.(net.Error)
	require(n == 0 && err != nil && (!ok || !timeout.Timeout()), "corrupt record did not terminate the connection: %v", err)
}

func verifyRecords(s listeners, corruptFinished, corruptBody bool) {
	conn := s.connect(s.secure, "")
	defer conn.Close()
	h := begin("http/1.1", nil, tls.TLS_AES_128_GCM_SHA256)
	for _, fragment := range [][]byte{h.transcript[:1], h.transcript[1:3], h.transcript[3:62], h.transcript[62:]} {
		send(conn, record(22, fragment))
	}
	h.receiveHello(receive(conn, 22, nil, 0))
	incoming := protect(h.serverHandshake, "")
	outgoing := protect(h.clientHandshake, "")
	proof := h.authenticate(s.identity, receive(conn, 22, &incoming, 0))
	if corruptFinished {
		proof[len(proof)-1] ^= 1
	}
	handshakeRecords := join(record(20, []byte{1}), outgoing.seal(0, 22, proof[:5]), outgoing.seal(1, 22, proof[5:]))
	incoming = protect(h.serverApp, "")
	outgoing = protect(h.clientApp, "")
	request := []byte("GET " + sumPath + " HTTP/1.1\r\n" + closeHost + "\r\n")
	if corruptFinished || corruptBody {
		application := outgoing.seal(0, 23, request)
		if corruptBody {
			application[len(application)-1] ^= 1
		}
		send(conn, join(handshakeRecords, application))
		requireRejected(conn)
		return
	}

	update := []byte{24, 0, 0, 1, 1}
	send(conn, join(handshakeRecords, outgoing.seal(0, 22, update[:3]), outgoing.seal(1, 22, update[3:])))
	require(bytes.Equal(receive(conn, 22, &incoming, 0), []byte{24, 0, 0, 1, 0}), "missing KeyUpdate reply")
	incoming = protect(expand(h.serverApp, "traffic upd", nil, 32), "")
	outgoing = protect(expand(h.clientApp, "traffic upd", nil, 32), "")
	send(conn, outgoing.seal(0, 23, request))
	response := receive(conn, 23, &incoming, 0)
	body := readResponse(bufio.NewReader(bytes.NewReader(response)), "GET", 200, "text/plain")
	require(string(body) == "55", "wrong response after KeyUpdate")
	require(bytes.Equal(receive(conn, 21, &incoming, 1), []byte{1, 0}), "expected close_notify")
}

func verifyTLS(s listeners) {
	conn := s.connect(s.secure, "")
	h := begin("http/1.1", nil, tls.TLS_CHACHA20_POLY1305_SHA256)
	send(conn, record(22, h.transcript))
	h.receiveHello(receive(conn, 22, nil, 0))
	conn.Close()
	verifyRecords(s, false, false)
	verifyRecords(s, true, false)
	verifyRecords(s, false, true)
	fmt.Println("TLS 1.3 fragmentation, authentication and key update passed")
}
