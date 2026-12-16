package main

import (
	"bufio"
	"bytes"
	"encoding/binary"
	"fmt"
	"io"
	"net"
	"net/http"
)

const opening = "GET /ws HTTP/1.1\r\nHost: localhost\r\nConnection: keep-alive, Upgrade\r\nUpgrade: WebSocket\r\n" +
	"Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n"

// clientFrame encodes masked data with the shortest valid length field.
func clientFrame(first byte, payload []byte) []byte {
	frame := []byte{first}
	switch {
	case len(payload) < 126:
		frame = append(frame, 128|byte(len(payload)))
	case len(payload) < 65536:
		frame = binary.BigEndian.AppendUint16(append(frame, 254), uint16(len(payload)))
	default:
		frame = binary.BigEndian.AppendUint64(append(frame, 255), uint64(len(payload)))
	}
	mask := [4]byte{0x37, 0xfa, 0x21, 0x3d}
	frame = append(frame, mask[:]...)
	for i, value := range payload {
		frame = append(frame, value^mask[i%len(mask)])
	}
	return frame
}

// checkServerFrame verifies framing independently of how the socket divides the response.
func checkServerFrame(reader *bufio.Reader, opcode byte, payload []byte) {
	first, err := reader.ReadByte()
	check(err)
	length, err := reader.ReadByte()
	check(err)
	require(first == 128|opcode && length < 128, "unexpected server frame %02x %02x", first, length)
	size := uint64(length)
	switch length {
	case 126:
		var extended uint16
		check(binary.Read(reader, binary.BigEndian, &extended))
		size = uint64(extended)
		require(size >= 126, "nonminimal 16-bit length")
	case 127:
		check(binary.Read(reader, binary.BigEndian, &size))
		require(size > 65535, "nonminimal 64-bit length")
	}
	require(size == uint64(len(payload)), "WebSocket frame size %d, expected %d", size, len(payload))
	actual := make([]byte, len(payload))
	_, err = io.ReadFull(reader, actual)
	check(err)
	require(bytes.Equal(actual, payload), "WebSocket opcode %d changed the payload", opcode)
}

func upgrade(socket net.Conn, initial []byte) *bufio.Reader {
	send(socket, append([]byte(opening), initial...))
	reader := bufio.NewReader(socket)
	reply, err := http.ReadResponse(reader, &http.Request{Method: "GET"})
	check(err)
	require(reply.StatusCode == 101 && reply.Header.Get("Sec-WebSocket-Accept") == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=" &&
		reply.Header.Get("Connection") == "Upgrade" && reply.Header.Get("Upgrade") == "websocket" &&
		reply.Header.Get("Content-Length") == "", "invalid WebSocket upgrade: %v", reply)
	return reader
}

func verifyMessages(socket net.Conn) {
	defer socket.Close()
	// The first read can contain both the end of the upgrade and the start of a split UTF-8 scalar.
	reader := upgrade(socket, clientFrame(1, []byte{0xf0, 0x9d}))
	packet := clientFrame(0x89, []byte("ping"))
	packet = append(packet, clientFrame(0x8a, nil)...)
	packet = append(packet, clientFrame(0x80, []byte{0x84, 0x9e})...)
	packet = append(packet, clientFrame(0x81, nil)...)
	send(socket, packet)
	checkServerFrame(reader, 10, []byte("ping"))
	checkServerFrame(reader, 1, []byte("𝄞"))
	checkServerFrame(reader, 1, nil)
	for _, size := range []int{0, 125, 126, 65535, 65536} {
		data := make([]byte, size)
		for i := range data {
			data[i] = byte(i)
		}
		frame := clientFrame(0x82, data)
		send(socket, frame[:1])
		send(socket, frame[1:])
		checkServerFrame(reader, 2, data)
	}
	closePayload := append([]byte{3, 232}, "done"...)
	send(socket, clientFrame(0x88, closePayload))
	checkServerFrame(reader, 8, closePayload)
}

// verifyWebSocket covers both transports, reserved bits, invalid continuations and early text rejection.
func verifyWebSocket(s listeners) {
	verifyMessages(s.connect(s.plain, ""))
	verifyMessages(s.connect(s.secure, "http/1.1"))
	for _, trial := range []struct {
		frame []byte
		code  uint16
	}{
		{[]byte{0x81, 0}, 1002},
		{[]byte{0x82, 254, 0, 1}, 1002},
		{[]byte{0x82, 255, 128, 0, 0, 0, 0, 0, 0, 0}, 1002},
		{clientFrame(0xc1, nil), 1002},
		{clientFrame(0x80, nil), 1002},
		{clientFrame(9, nil), 1002},
		{clientFrame(0x88, []byte{3}), 1002},
		{clientFrame(0x88, []byte{3, 238}), 1002},
		{clientFrame(0x88, []byte{3, 232, 0xff}), 1007},
		{clientFrame(0x81, []byte{0xf0}), 1007},
		{clientFrame(0x81, []byte{0xf4, 0x90, 0x80, 0x80})[:8], 1007},
		{clientFrame(1, []byte{0xed, 0xa0}), 1007},
		{append(clientFrame(1, []byte{0xe0}), clientFrame(0x80, []byte{0x80, 0x80})...), 1007},
	} {
		conn := s.connect(s.plain, "")
		reader := upgrade(conn, trial.frame)
		checkServerFrame(reader, 8, binary.BigEndian.AppendUint16(nil, trial.code))
		conn.Close()
	}
	for _, trial := range []struct {
		original, replacement string
		status                int
	}{
		{"dGhlIHNhbXBsZSBub25jZQ==", "dGhlIHNhbXBsZSBub25jZR==", 400},
		{"Connection: keep-alive, Upgrade", "Connection: keep-alive", 400},
		{"Version: 13", "Version: 13\r\nSec-WebSocket-Version: 13", 400},
		{"Version: 13", "Version: 12", 426},
	} {
		conn := s.connect(s.plain, "")
		send(conn, bytes.Replace([]byte(opening), []byte(trial.original), []byte(trial.replacement), 1))
		reply, err := http.ReadResponse(bufio.NewReader(conn), &http.Request{Method: "GET"})
		check(err)
		require(reply.StatusCode == trial.status, "invalid upgrade returned %s", reply.Status)
		if trial.status == 426 {
			require(reply.Header.Get("Upgrade") == "websocket" && reply.Header.Get("Connection") == "Upgrade",
				"missing WebSocket upgrade fields")
			require(reply.Header.Get("Sec-WebSocket-Version") == "13", "missing supported WebSocket version")
		}
		reply.Body.Close()
		conn.Close()
	}
	fmt.Println("WebSocket upgrade, fragmentation, text, binary, controls and errors passed")
}
