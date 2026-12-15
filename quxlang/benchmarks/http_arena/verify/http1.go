package main

import (
	"bufio"
	"bytes"
	"encoding/json"
	"fmt"
	"io"
	"net"
	"net/http"
	"os"
	"reflect"
	"strconv"
	"strings"
	"time"
)

const (
	sumPath   = "/baseline11?a=13&b=42"
	host      = "Host: localhost\r\n"
	closeHost = host + "Connection: close\r\n"
)

func send(socket net.Conn, payload []byte) {
	n, err := socket.Write(payload)
	check(err)
	require(n == len(payload), "short write: %d of %d", n, len(payload))
}

func readResponse(reader *bufio.Reader, method string, status int, media string) []byte {
	reply, err := http.ReadResponse(reader, &http.Request{Method: method})
	check(err)
	defer reply.Body.Close()
	require(reply.StatusCode == status, "expected HTTP %d, got %s", status, reply.Status)
	if media != "" {
		require(reply.Header.Get("Content-Type") == media, "unexpected media type for %s: %s", method, reply.Header.Get("Content-Type"))
	}
	body, err := io.ReadAll(reply.Body)
	check(err)
	if method == "HEAD" {
		require(len(body) == 0 && reply.ContentLength == 2, "incorrect HEAD response")
	} else if status == 200 {
		require(int64(len(body)) == reply.ContentLength, "response length mismatch")
	}
	return body
}

func (s listeners) request(request string, status int, media string) []byte {
	conn := s.connect(s.plain, "")
	defer conn.Close()
	send(conn, []byte(request))
	return readResponse(bufio.NewReader(conn), strings.SplitN(request, " ", 2)[0], status, media)
}

func verifyJSON(body []byte, count, factor int) {
	data, err := os.ReadFile(*dataset)
	check(err)
	var records []map[string]any
	check(json.Unmarshal(data, &records))
	require(len(records) == 50, "expected 50 records")
	for _, entry := range records[:count] {
		entry["total"] = entry["price"].(float64) * entry["quantity"].(float64) * float64(factor)
	}
	var got struct {
		Count int
		Items []map[string]any
	}
	check(json.Unmarshal(body, &got))
	require(got.Count == count && reflect.DeepEqual(got.Items, records[:count]), "incorrect JSON response for count %d and multiplier %d", count, factor)
}

func verifyStream(s listeners, address, protocol string) {
	conn := s.connect(address, protocol)
	defer conn.Close()
	reader := bufio.NewReader(conn)
	var pipeline strings.Builder
	for i := 0; i < 64; i++ {
		fmt.Fprintf(&pipeline, "GET /baseline11?a=%d&b=172 HTTP/1.1\r\n%s\r\n", i, host)
	}
	send(conn, []byte(pipeline.String()))
	for i := 0; i < 64; i++ {
		body := readResponse(reader, "GET", 200, "text/plain")
		require(string(body) == strconv.Itoa(172+i), "pipeline response %d out of order", i)
	}

	send(conn, []byte("POST /echo HTTP/1.1\r\n"+host+"Content-Length: 76800\r\nExpect: 100-continue\r\n\r\n"))
	readResponse(reader, "POST", 100, "")
	data := make([]byte, 76800)
	for i := range data {
		data[i] = byte(i)
	}
	send(conn, data)
	require(bytes.Equal(readResponse(reader, "POST", 200, "application/octet-stream"), data), "binary echo mismatch")

	// A TLS 1.3 record adds the inner content type to each application write.
	if protocol != "" {
		for _, size := range []int{62, 63, 64, 254, 255, 256, 510, 511, 512, 1022, 1023, 1024, 2046, 2047, 2048} {
			body := randomBytes(size)
			send(conn, fmt.Appendf(nil, "POST /echo HTTP/1.1\r\n%sContent-Length: %d\r\n\r\n", host, size))
			send(conn, body)
			echo := readResponse(reader, "POST", 200, "application/octet-stream")
			require(bytes.Equal(echo, body), "TLS binary echo mismatch at %d bytes", size)
		}
	}

	for _, pair := range [][2]int{{1, 3}, {5, 7}, {10, 2}, {15, 5}, {25, 4}, {40, 8}, {50, 6}} {
		n, m := pair[0], pair[1]
		send(conn, fmt.Appendf(nil, "GET /json/%d?m=%d HTTP/1.1\r\n%s\r\n", n, m, host))
		verifyJSON(readResponse(reader, "GET", 200, "application/json"), n, m)
	}
	send(conn, []byte("HEAD "+sumPath+" HTTP/1.1\r\n"+host+"\r\nGET "+sumPath+" HTTP/1.1\r\n"+closeHost+"\r\n"))
	readResponse(reader, "HEAD", 200, "text/plain")
	require(string(readResponse(reader, "GET", 200, "text/plain")) == "55", "incorrect response after HEAD")
	_, err := reader.ReadByte()
	require(err == io.EOF, "connection failed to close cleanly: %v", err)
}

// Each split is sent on a fresh connection. Time between the two writes lets the server
// process partial request lines, header fields, chunk delimiters and body bytes.
func verifySplits(s listeners) {
	get := "GET " + sumPath + " HTTP/1.1\r\n"
	post := "POST " + sumPath + " HTTP/1.1\r\n"
	length := "Content-Type: text/plain\r\nContent-Length: 2\r\n\r\n20"
	chunked := "Content-Type: text/plain\r\nTransfer-Encoding: chunked\r\n\r\n"
	more := "User-Agent: client\r\nAccept: */*\r\nAccept-Encoding: gzip\r\n"
	tests := []struct{ wire, expected string }{
		{get + closeHost + "\r\n", "55"},
		{get + closeHost + more + "\r\n", "55"},
		{get + strings.ToLower(closeHost) + "\r\n", "55"},
		{"GET /baseline11?a=144&b=641 HTTP/1.1\r\n" + closeHost + "\r\n", "785"},
		{post + closeHost + length, "75"},
		{post + strings.ToLower(closeHost+length), "75"},
		{"POST /baseline11?a=345&b=764 HTTP/1.1\r\n" + closeHost + "Content-Length: 3\r\n\r\n291", "1400"},
		{post + closeHost + chunked + "2\r\n20\r\n0\r\n\r\n", "75"},
		{post + closeHost + chunked + "1\r\n2\r\n1\r\n0\r\n0\r\n\r\n", "75"},
	}
	count := 0
	for _, test := range tests {
		connections := make([]net.Conn, len(test.wire)-1)
		for i := range connections {
			connections[i] = s.connect(s.plain, "")
			send(connections[i], []byte(test.wire[:i+1]))
		}
		time.Sleep(15 * time.Millisecond)
		for i, conn := range connections {
			send(conn, []byte(test.wire[i+1:]))
			got := readResponse(bufio.NewReader(conn), strings.SplitN(test.wire, " ", 2)[0], 200, "text/plain")
			require(string(got) == test.expected, "bad result after split %d of %q", i+1, test.wire)
			check(conn.Close())
			count++
		}
	}
	fmt.Printf("HTTP/1.1 passed %d split requests\n", count)
}

func verifyHTTP1(s listeners) {
	verifyStream(s, s.plain, "")
	verifyStream(s, s.secure, "http/1.1")
	verifySplits(s)
	longHeader := "GET " + sumPath + " HTTP/1.1\r\n" + closeHost + "X: " + strings.Repeat("a", 65536) + "\r\n\r\n"
	require(string(s.request(longHeader, 200, "text/plain")) == "55", "long header changed the response")
	body := strings.Repeat("0", 8<<20) + "7"
	largePost := "POST " + sumPath + " HTTP/1.1\r\n" + closeHost + "Content-Length: " + strconv.Itoa(len(body)) + "\r\n\r\n" + body
	require(string(s.request(largePost, 200, "text/plain")) == "62", "incorrect large POST result")
	verifyJSON(s.request("GET /json/1 HTTP/1.1\r\n"+closeHost+"\r\n", 200, "application/json"), 1, 1)
	for _, test := range []struct {
		wire string
		code int
	}{
		{"GET /missing HTTP/1.1\r\n" + closeHost + "\r\n", 404},
		{"DELETE /echo HTTP/1.1\r\n" + closeHost + "\r\n", 405},
		{"GET /baseline11?a=18446744073709551615&b=1 HTTP/1.1\r\n" + closeHost + "\r\n", 400},
		{"GET /baseline11?a=123 HTTP/1.1\r\n" + closeHost + "\r\n", 400},
		{"GET /json/1?m= HTTP/1.1\r\n" + closeHost + "\r\n", 400},
		{"GET /json/51 HTTP/1.1\r\n" + closeHost + "\r\n", 400},
		{"GET / HTTP/1.1\r\n\r\n", 400},
		{"GET / HTTP/1.1\r\n" + closeHost + host + "\r\n", 400},
		{"POST /echo HTTP/1.1\r\n" + host + "Expect: invalid\r\nContent-Length: 1\r\n\r\n", 417},
		{"POST /echo HTTP/1.1\r\n" + host + "Content-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n", 400},
		{"POST /echo HTTP/1.1\r\n" + host + "Content-Length: 1\r\nContent-Length: 2\r\n\r\nab", 400},
		{"POST /echo HTTP/1.1\r\n" + host + "Transfer-Encoding: chunked\r\n\r\nz\r\n", 400},
	} {
		s.request(test.wire, test.code, "")
	}
	fmt.Println("HTTP/1.1 and HTTPS passed")
}
