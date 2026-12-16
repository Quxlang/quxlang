package main

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"io"
	"net"
	"net/http"
	"strconv"
)

// A single connection carries all concurrent exchanges and both directions of the large body.
func verifyMultiplexing(s listeners, secure bool) {
	protocols := new(http.Protocols)
	protocols.SetHTTP2(secure)
	protocols.SetUnencryptedHTTP2(!secure)
	transport := &http.Transport{Protocols: protocols, MaxConnsPerHost: 1, TLSClientConfig: s.tlsConfig("h2")}
	defer transport.CloseIdleConnections()
	client := &http.Client{Transport: transport, Timeout: timeout}
	origin := "http://" + s.h2c
	if secure {
		origin = "https://" + s.h2
		verifyUnary(client, origin)
	} else {
		verifyUnary(client, "http://"+s.plain)
	}
	verifyCompliance(client, origin, 2)
	verifyJSONArrays(client, origin, 2)
	data := make([]byte, 65539)
	for i := range data {
		data[i] = byte(i)
	}
	resp, err := client.Post(origin+"/echo", "application/octet-stream", bytes.NewReader(data))
	check(err)
	result, err := io.ReadAll(resp.Body)
	resp.Body.Close()
	check(err)
	require(resp.ProtoMajor == 2 && resp.StatusCode == 200 && bytes.Equal(result, data), "HTTP/2 echo failed")
	outcomes := make(chan error, 100)
	for i := range cap(outcomes) {
		go func() {
			response, err := client.Get(fmt.Sprintf("%s/baseline2?a=%d&b=37", origin, i))
			if err == nil {
				var body []byte
				body, err = io.ReadAll(response.Body)
				response.Body.Close()
				if err == nil && (response.ProtoMajor != 2 || response.StatusCode != 200 ||
					response.Header.Get("Content-Type") != "text/plain" || response.ContentLength != int64(len(body)) ||
					string(body) != strconv.Itoa(i+37)) {
					err = fmt.Errorf("unexpected HTTP/2 result for request %d: %s, %q", i, response.Status, body)
				}
			}
			outcomes <- err
		}()
	}
	for range cap(outcomes) {
		check(<-outcomes)
	}
}

func appendFrame(dst []byte, kind, flags byte, id uint32, data []byte) []byte {
	dst = append(dst, byte(len(data)>>16), byte(len(data)>>8), byte(len(data)), kind, flags)
	dst = binary.BigEndian.AppendUint32(dst, id)
	return append(dst, data...)
}

func sendFrame(c net.Conn, kind, flags byte, id uint32, data []byte) {
	send(c, appendFrame(nil, kind, flags, id, data))
}

func readFrame(c net.Conn) (byte, byte, uint32, []byte) {
	var header [9]byte
	_, err := io.ReadFull(c, header[:])
	check(err)
	size := binary.BigEndian.Uint32(header[:4]) >> 8
	require(size <= 16384, "oversized HTTP/2 frame")
	data := make([]byte, size)
	_, err = io.ReadFull(c, data)
	check(err)
	return header[3], header[4], binary.BigEndian.Uint32(header[5:]), data
}

// A zero initial window stalls both streams. Updating stream three must let it finish first.
func verifyWindows(s listeners) {
	conn := s.connect(s.h2c, "")
	defer conn.Close()
	send(conn, []byte("PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"))
	sendFrame(conn, 4, 0, 0, []byte{0, 4, 0, 0, 0, 0})
	kind, flags, _, _ := readFrame(conn)
	require(kind == 4 && flags == 0, "missing server settings")
	sendFrame(conn, 4, 1, 0, nil)
	for _, id := range []uint32{1, 3} {
		path := fmt.Sprintf("/baseline2?a=%d&b=9", id)
		fields := append([]byte{0x82, 0x86, 0x01, 9}, "localhost"...)
		fields = append(fields, 4, byte(len(path)))
		sendFrame(conn, 1, 1, id, fields)
		sendFrame(conn, 9, 4, id, []byte(path))
	}
	var seen int
	for seen != 2 {
		kind, _, _, _ := readFrame(conn)
		if kind == 1 {
			seen++
		} else {
			require(kind == 4, "unexpected frame %d before window update", kind)
		}
	}
	for _, stream := range []uint32{3, 1} {
		sendFrame(conn, 8, 0, stream, []byte{0, 0, 0, 2})
		kind, flags, id, data := readFrame(conn)
		require(kind == 0 && flags&1 != 0 && id == stream && string(data) == strconv.Itoa(int(stream)+9), "unexpected stream after window update")
	}
	sendFrame(conn, 6, 0, 0, []byte{1})
	kind, _, _, data := readFrame(conn)
	require(kind == 7 && len(data) >= 8 && binary.BigEndian.Uint32(data[4:]) == 6, "malformed PING must produce GOAWAY FRAME_SIZE_ERROR")
}

// The connection holds many incomplete requests, finishes their bodies in reverse order,
// then releases the entire response queue with a single SETTINGS update.
func verifyPendingStreams(s listeners) {
	const streams = 513
	conn := s.connect(s.h2c, "")
	defer conn.Close()
	send(conn, []byte("PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"))
	sendFrame(conn, 4, 0, 0, []byte{0, 4, 0, 0, 0, 0})
	kind, flags, _, _ := readFrame(conn)
	require(kind == 4 && flags == 0, "missing server settings")
	sendFrame(conn, 4, 1, 0, nil)
	var batch []byte
	for index := range streams {
		path := fmt.Sprintf("/baseline2?a=%d&b=1", index)
		fields := join([]byte{0x83, 0x86, 1, 9}, []byte("localhost"), []byte{4}, vector(1, []byte(path)))
		batch = appendFrame(batch, 1, 4, uint32(2*index+1), fields)
	}
	for index := streams - 1; index >= 0; index-- {
		batch = appendFrame(batch, 0, 1, uint32(2*index+1), []byte(strconv.Itoa(index)))
	}
	send(conn, batch)
	for index := streams - 1; index >= 0; {
		kind, flags, id, _ := readFrame(conn)
		if kind == 4 {
			continue
		}
		require(kind == 1 && flags&1 == 0 && id == uint32(2*index+1), "expected pending response %d, got frame %d on %d", index, kind, id)
		index--
	}
	sendFrame(conn, 4, 0, 0, []byte{0, 4, 0, 0, 255, 255})
	var done [streams]bool
	for received := 0; received < streams; {
		kind, flags, id, data := readFrame(conn)
		if kind == 4 {
			continue
		}
		require(kind == 0 && flags&1 != 0 && id%2 == 1 && id/2 < streams && !done[id/2], "unexpected pending stream %d", id)
		require(string(data) == strconv.Itoa(int(id)), "wrong pending stream body on %d", id)
		done[id/2] = true
		received++
	}
}

// A SETTINGS reduction can make an existing window negative. Only a positive window permits DATA.
func verifyWindowReduction(s listeners) {
	conn := s.connect(s.h2c, "")
	defer conn.Close()
	send(conn, []byte("PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"))
	sendFrame(conn, 4, 0, 0, []byte{0, 4, 0, 0, 0, 1})
	kind, flags, _, _ := readFrame(conn)
	require(kind == 4 && flags == 0, "missing server settings")
	sendFrame(conn, 4, 1, 0, nil)
	for _, id := range []uint32{1, 3} {
		fields := join([]byte{0x82, 0x86, 1, 9}, []byte("localhost"), []byte{4}, vector(1, []byte("/baseline2?a=10&b=2")))
		sendFrame(conn, 1, 5, id, fields)
		for {
			kind, flags, stream, content := readFrame(conn)
			if kind == 4 || kind == 1 {
				continue
			}
			require(kind == 0 && stream == id && flags&1 == 0 && string(content) == "1", "incorrect partial DATA")
			break
		}
	}
	sendFrame(conn, 4, 0, 0, []byte{0, 4, 0, 0, 0, 0})
	kind, flags, _, _ = readFrame(conn)
	require(kind == 4 && flags == 1, "missing SETTINGS acknowledgement")
	sendFrame(conn, 8, 0, 1, []byte{0, 0, 0, 1})
	sendFrame(conn, 3, 0, 3, []byte{0, 0, 0, 8})
	sendFrame(conn, 6, 0, 0, []byte("boundary"))
	kind, flags, _, _ = readFrame(conn)
	require(kind == 6 && flags == 1, "stream emitted DATA at zero credit")
	// GOAWAY stops admission. The existing stream must remain eligible for new credit.
	sendFrame(conn, 7, 0, 0, make([]byte, 8))
	kind, _, _, shutdown := readFrame(conn)
	require(kind == 7 && len(shutdown) >= 8 && binary.BigEndian.Uint32(shutdown) == 3 &&
		binary.BigEndian.Uint32(shutdown[4:]) == 0, "incorrect last stream in GOAWAY")
	fields := join([]byte{0x82, 0x86, 1, 9}, []byte("localhost"), []byte{4}, vector(1, []byte("/baseline2?a=7&b=2")))
	sendFrame(conn, 1, 5, 5, fields)
	sendFrame(conn, 4, 0, 0, []byte{0, 4, 0, 0, 0, 1})
	kind, flags, _, _ = readFrame(conn)
	require(kind == 4 && flags == 1, "missing SETTINGS acknowledgement after restoring credit")
	kind, flags, id, data := readFrame(conn)
	require(kind == 0 && flags&1 != 0 && id == 1 && string(data) == "2", "response did not resume at its saved offset")
	sendFrame(conn, 6, 0, 0, []byte("complete"))
	kind, flags, _, _ = readFrame(conn)
	require(kind == 6 && flags == 1, "reset stream was resumed")
}

func verifyHTTP2(s listeners) {
	verifyMultiplexing(s, false)
	verifyMultiplexing(s, true)
	verifyUnaryWindow(s)
	verifyWindows(s)
	verifyWindowReduction(s)
	verifyPendingStreams(s)
	fmt.Println("HTTP/2 and h2c passed")
}
