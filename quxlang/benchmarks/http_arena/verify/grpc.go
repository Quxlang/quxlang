package main

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"io"
	"net/http"
	"os"
	"time"
)

const unarySumPath = "/benchmark.BenchmarkService/GetSum"

func grpcMessage(protobuf []byte) []byte {
	return append([]byte{0}, vector(4, protobuf)...)
}

func sumRequest(left, right int32) []byte {
	fields := binary.AppendUvarint([]byte{8}, uint64(left))
	return grpcMessage(binary.AppendUvarint(append(fields, 16), uint64(right)))
}

// verifyUnary checks status after consuming the response, when net/http exposes trailers.
func verifyUnary(client *http.Client, origin string) {
	cases := []struct {
		request []byte
		result  int32
		status  string
	}{
		{sumRequest(1, 2), 3, "0"},
		{sumRequest(1234, 98765), 99999, "0"},
		{sumRequest(-1234, 300), -934, "0"},
		{sumRequest(-2147483648, 0), -2147483648, "0"},
		{sumRequest(2147483647, 1), 0, "11"},
		{sumRequest(-2147483648, -1), 0, "11"},
		{grpcMessage(nil), 0, "0"},
		{grpcMessage([]byte{8, 1, 26, 2, 8, 9, 8, 4}), 4, "0"},
		{grpcMessage([]byte{8, 128}), 0, "3"},
		{grpcMessage([]byte{0}), 0, "3"},
		{grpcMessage([]byte{26, 5, 8, 3}), 0, "3"},
		{grpcMessage([]byte{27, 36}), 0, "3"},
		{[]byte{1, 0, 0, 0, 0}, 0, "12"},
		{[]byte{2, 0, 0, 0, 0}, 0, "3"},
		{[]byte{0, 0, 0, 0, 1}, 0, "3"},
		{[]byte{0, 0, 0, 0}, 0, "3"},
		{join(sumRequest(1, 3), sumRequest(4, 5)), 0, "3"},
	}
	for _, trial := range cases {
		request, err := http.NewRequest("POST", origin+unarySumPath, bytes.NewReader(trial.request))
		check(err)
		request.Header.Set("Content-Type", "application/grpc+proto")
		request.Header.Set("TE", "trailers")
		reply, err := client.Do(request)
		check(err)
		data, err := io.ReadAll(reply.Body)
		check(err)
		check(reply.Body.Close())
		require(reply.ProtoMajor == 2 && reply.StatusCode == 200 && reply.Header.Get("Content-Type") == "application/grpc",
			"gRPC response: %s %s, %v", reply.Proto, reply.Status, reply.Header)
		require(reply.Trailer.Get("Grpc-Status") == trial.status && reply.Header.Get("Grpc-Status") == "",
			"gRPC input %x expected trailer %s, received %v", trial.request, trial.status, reply.Trailer)
		var expected []byte
		if trial.status == "0" {
			var fields []byte
			if trial.result != 0 {
				fields = binary.AppendUvarint([]byte{8}, uint64(trial.result))
			}
			expected = grpcMessage(fields)
		}
		require(bytes.Equal(data, expected), "gRPC input %x produced %x, expected %x", trial.request, data, expected)
	}
	reply, err := client.Post(origin+unarySumPath, "application/json", bytes.NewReader(sumRequest(1, 2)))
	check(err)
	check(reply.Body.Close())
	require(reply.StatusCode == http.StatusUnsupportedMediaType, "unsupported gRPC media type returned %s", reply.Status)
}

// A split prior-knowledge preface and a zero stream window exercise both protocol selection
// and trailing HEADERS after a suspended response resumes.
func verifyUnaryWindow(s listeners) {
	conn := s.connect(s.plain, "")
	defer conn.Close()
	send(conn, []byte("PRI * HTTP/2.0\r\n"))
	check(conn.SetReadDeadline(time.Now().Add(40 * time.Millisecond)))
	var probe [1]byte
	_, err := conn.Read(probe[:])
	require(err != nil && os.IsTimeout(err), "partial HTTP/2 preface triggered a premature response")
	check(conn.SetReadDeadline(time.Now().Add(timeout)))
	send(conn, appendFrame([]byte("\r\nSM\r\n\r\n"), 4, 0, 0, []byte{0, 4, 0, 0, 0, 0}))
	fields := join([]byte{0x83, 0x86, 1}, vector(1, []byte("localhost")),
		[]byte{4}, vector(1, []byte(unarySumPath)),
		[]byte{0}, vector(1, []byte("content-type")), vector(1, []byte("application/grpc")),
		[]byte{0}, vector(1, []byte("te")), vector(1, []byte("trailers")))
	for _, id := range []uint32{1, 3} {
		sendFrame(conn, 1, 4, id, fields)
		sendFrame(conn, 0, 1, id, sumRequest(int32(id), 17))
	}
	for seen := 0; seen < 2; {
		kind, flags, id, _ := readFrame(conn)
		switch kind {
		case 4:
			if flags == 0 {
				sendFrame(conn, 4, 1, 0, nil)
			}
		case 1:
			require(flags == 4 && id == uint32(2*seen+1), "gRPC headers ended a blocked stream")
			seen++
		default:
			require(kind == 8, "unexpected frame %d before gRPC window update", kind)
		}
	}
	for _, stream := range []uint32{3, 1} {
		sendFrame(conn, 8, 0, stream, []byte{0, 0, 0, 7})
		kind, flags, id, data := readFrame(conn)
		require(kind == 0 && flags == 0 && id == stream && bytes.Equal(data, grpcMessage([]byte{8, byte(stream + 17)})),
			"incorrect gRPC DATA frame on stream %d", id)
		kind, flags, id, _ = readFrame(conn)
		require(kind == 1 && flags == 5 && id == stream, "missing gRPC trailers on stream %d", id)
	}
	fmt.Println("Unary gRPC over shared h2c and TLS, protobuf values, errors and flow control passed")
}
